#!/usr/bin/env python3
"""Do the entries of the queue folder.

`<issue>` starts a Claude session. `bugs` starts one for all the Bugs that are
"Todo", when nothing else waits. These sessions run one at a time. A
`reply-<issue>` or `reply-bugs` session, for a comment or a review, runs beside
them. `merge-<pr>` merges an approved pull request. `remove-<pr>` removes the
worktree of a closed pull request. No entry runs while a session works on the
same branch.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import time
import uuid
from pathlib import Path

from enqueue import BUGS_BRANCH, FEATURE_BRANCH, REPO, TASK_BRANCH, TODO, issue_of

BOT = "charlesfleche-bot"
USER = "charlesfleche"
SESSION_TIMEOUT = 6 * 60 * 60  # seconds
# The types of the Angular convention, the default of semantic-release.
TYPES = ("build", "chore", "ci", "docs", "feat", "fix", "perf", "refactor", "revert",
         "style", "test")
POLL = 0.5  # seconds between two looks at the queue while a session runs
BACKLOG = 2  # The status.id of GitHub, like TODO.
FIND_BUGS = Path(__file__).resolve().parents[2] / ".claude/skills/do/find-bugs.graphql"
# 100 is the largest number of sub-issues that GitHub permits.
SUB_ISSUES = """query ($owner: String!, $name: String!, $number: Int!) {
  repository(owner: $owner, name: $name) {
    issue(number: $number) {
      subIssues(first: 100) { nodes { number state issueType { name } } }
    }
  }
}"""


def check_token():
    if not os.environ.get("GH_TOKEN"):
        raise RuntimeError("GH_TOKEN is not set")
    login = subprocess.run(
        ["gh", "api", "user", "--jq", ".login"],
        check=True, stdout=subprocess.PIPE, text=True, timeout=30,
    ).stdout.strip()
    if login != BOT:
        raise RuntimeError(f"GH_TOKEN is the token of {login}, not of {BOT}")


def gh(*args, **kwargs):
    return subprocess.run(
        ["gh", *args], check=True, stdout=subprocess.PIPE, text=True, timeout=60,
        **kwargs,
    ).stdout


def semantic(title):
    """Whether title is `<type>(<scope>)!: <description>`, scope and `!` optional."""
    return re.fullmatch(rf"({'|'.join(TYPES)})(\([^()]+\))?!?: \S.*", title)


def view(number):
    return json.loads(gh(
        "pr", "view", number, "--repo", REPO, "--json",
        "state,isDraft,isCrossRepository,baseRefName,headRefName,headRefOid,title,"
        "closingIssuesReferences"))


def approval(number):
    """The last review of the user that approves or blocks, if it approves."""
    pages = json.loads(gh(
        "api", f"repos/{REPO}/pulls/{number}/reviews", "--paginate", "--slurp"))
    reviews = [
        r for page in pages for r in page
        if (r["user"] or {}).get("login") == USER
        and r["state"] in ("APPROVED", "CHANGES_REQUESTED", "DISMISSED")
        # An approval that Claude wrote as the user does not count.
        and not (r["state"] == "APPROVED" and (r["body"] or "").startswith("<!-- claude:"))
    ]
    if reviews and reviews[-1]["state"] == "APPROVED":
        return reviews[-1]


def commits(base, sha):
    pages = json.loads(gh(
        "api", f"repos/{REPO}/compare/{base}...{sha}", "--paginate", "--slurp"))
    return {c["sha"] for page in pages for c in page["commits"]}


def own_pulls(state, fields, *filters):
    """The pull requests, drafts too, without those of forks."""
    pulls = json.loads(gh(
        "pr", "list", "--repo", REPO, *filters, "--state", state,
        "--limit", "5000", "--json", f"number,headRefOid,isCrossRepository,{fields}"))
    return [p for p in pulls if not p["isCrossRepository"]]


def feature_of(branch):
    """The Feature branch of a Task branch. None for another branch."""
    if re.fullmatch(TASK_BRANCH, branch):
        return branch.rsplit("/", 1)[0] + "/main"


def task_pulls(feature, state, fields):
    """The pull requests of the Tasks of the Feature branch, whatever their base."""
    return [p for p in own_pulls(state, f"headRefName,{fields}")
            if feature_of(p["headRefName"]) == feature]


def retarget(number, base):
    gh("pr", "edit", str(number), "--repo", REPO, "--base", base)
    print(f"#{number}: the base is now {base}")


def blocker(number, branch, base, sha):
    """The pull request of another branch that is not merged, but that sha has
    commits of, if any."""
    branches = {}
    for pr in sorted(task_pulls(base, "all", "state"), key=lambda p: p["number"]):
        branches.setdefault(pr["headRefName"], []).append(pr)
    # A branch can have a closed pull request and a new one. Its first one gives
    # its age, its last one its state.
    age = branches.pop(branch, [{"number": int(number)}])[0]["number"]
    mine = commits(base, sha)
    # Shared commits have no direction: /do opens the pull request at the start of
    # a Task, so only an older one can be a dependency.
    for pulls in branches.values():
        first, last = pulls[0], pulls[-1]
        # Not only its head: it can have new commits after sha branched from it.
        if (first["number"] < age and last["state"] != "MERGED"
                and mine & commits(base, last["headRefOid"])):
            return last


def open_tasks(feature, branch, closing):
    """The open Tasks and Bugs of the Feature that are not done: its pull request
    does not close them, and they have no merged or closed pull request."""
    owner, name = REPO.split("/")
    data = json.loads(gh(
        "api", "graphql", "-f", f"query={SUB_ISSUES}", "-f", f"owner={owner}",
        "-f", f"name={name}", "-F", f"number={feature}"))
    # By branch name: GitHub links no issue to a pull request to a Feature branch.
    states = {}
    for p in task_pulls(branch, "all", "state,baseRefName"):
        state = p["state"]
        # Merged into the branch of another Task: done only when the Feature has it.
        if (state == "MERGED" and p["baseRefName"] != branch
                and commits(branch, p["headRefOid"])):
            state = "OPEN"
        task = re.fullmatch(TASK_BRANCH, p["headRefName"])
        states.setdefault(int(task[2]), set()).add(state)
    return sorted(
        i["number"] for i in data["data"]["repository"]["issue"]["subIssues"]["nodes"]
        if i["state"] == "OPEN" and (i["issueType"] or {}).get("name") in ("Task", "Bug")
        and i["number"] not in closing
        and (i["number"] not in states or "OPEN" in states[i["number"]]))


def waiting_marker(number):
    return f"<!-- claude:waiting {number} -->"


def resume(number, feature, queue):
    """Queue the approvals that waited for the closed pull request."""
    marker = waiting_marker(number)
    # shortcut: gh gives only the first 100 comments, paginate if a Task gets more.
    for pr in task_pulls(feature, "open", "comments"):
        if any((c["author"] or {}).get("login") == BOT and c["body"].startswith(marker)
               for c in pr["comments"]):
            review = approval(str(pr["number"]))
            if review and review["commit_id"] == pr["headRefOid"]:
                entry = queue / f"merge-{pr['number']}"
                entry.touch()
                # Before all sessions: they can push, and the approval gets old.
                os.utime(entry, (0, 0))


def merge(number, queue):
    check_token()
    pr = view(number)
    base = pr["baseRefName"]
    # A stacked Task: its base is the branch of another Task of its Feature.
    stacked = feature_of(base)
    if stacked != feature_of(pr["headRefName"]):
        stacked = None
    # The branch that gets the code: never the branch of another Task.
    target = stacked or base
    feature = re.fullmatch(FEATURE_BRANCH, target)
    # The approval can be old: check the pull request again.
    if (pr["state"] != "OPEN" or pr["isDraft"] or pr["isCrossRepository"]
            or not (feature or target == "main")):
        print(f"#{number}: not merged: closed, a draft, a fork, or another base")
        return
    review = approval(number)
    if not review:
        print(f"#{number}: not merged: the approval does not hold anymore")
        return
    below = None
    if stacked:
        pulls = [p for p in task_pulls(stacked, "all", "state")
                 if p["headRefName"] == base]
        if not pulls:
            print(f"#{number}: not merged: no pull request for its base")
            return
        below = max(pulls, key=lambda p: p["number"])
        # remove_worktree() did not change the base yet, or it failed.
        if below["state"] == "MERGED":
            retarget(number, stacked)
            below = None
    if feature and (other := below or blocker(
            number, pr["headRefName"], target, review["commit_id"])):
        first = other["number"]
        print(f"#{number}: not merged: it waits for #{first}")
        todo = (f"is not merged. Approve #{first} first" if other["state"] == "OPEN"
                else "was closed without a merge. `/do` removes these commits, and"
                     " this pull request then needs a new approval. To keep them,"
                     f" reopen #{first} and approve it")
        gh("pr", "comment", number, "--repo", REPO, "--body-file", "-", input=(
            f"{waiting_marker(first)}\nNot merged: this pull request has commits of"
            f" #{first}, which {todo}. After that merge, this approval merges this"
            " pull request, if it got no new commit.\n"))
        return
    whole = not feature and re.fullmatch(FEATURE_BRANCH, pr["headRefName"])
    closing = {i["number"] for i in pr["closingIssuesReferences"]}
    if whole and (tasks := open_tasks(int(whole[1]), pr["headRefName"], closing)):
        names = ", ".join(f"#{task}" for task in tasks)
        print(f"#{number}: not merged: open Tasks: {names}")
        gh("pr", "comment", number, "--repo", REPO, "--body-file", "-", input=(
            f"{waiting_marker(tasks[0])}\nNot merged: the Feature has open Tasks"
            f" that this pull request does not close: {names}. Do them (set their status to \"Todo\"), or close their"
            " issues. Then approve this pull request again.\n"))
        return
    # The squash makes the title the commit title on main, which gives the version.
    if not feature and not semantic(pr["title"]):
        report_failure(
            number, pr["headRefName"],
            "The title is not a semantic commit title: <type>(<scope>)!: <description>,"
            f" with the scope and the ! optional. The types are: {', '.join(TYPES)}.",
            queue)
        return
    # Ask before the merge: a failure after it would lose the comments. A Feature
    # starts in all cases, so only main needs this.
    comments = not feature and ((review["body"] or "").strip() or json.loads(gh(
        "api", f"repos/{REPO}/pulls/{number}/reviews/{int(review['id'])}/comments")))
    # Without --subject, GitHub takes the title of the commit of a branch with only
    # one, and the title can change after the check.
    method = (["--merge"] if feature
              else ["--squash", "--subject", f"{pr['title']} (#{number})"])
    try:
        gh("pr", "merge", number, "--repo", REPO, *method,
           "--match-head-commit", review["commit_id"], stderr=subprocess.PIPE)
    except subprocess.SubprocessError as error:
        if view(number)["state"] != "MERGED":
            reason = getattr(error, "stderr", None) or str(error)
            report_failure(number, pr["headRefName"], reason, queue)
            return
    print(f"#{number}: merged")
    # The bot merged: the hook drops the event, so queue the next work here.
    (queue / f"remove-{number}").touch()
    if feature:
        (queue / str(int(feature[1]))).touch()
    elif comments and (issue := issue_of(pr["headRefName"])) is not None:
        (queue / f"reply-{issue}").touch()


def report_failure(number, branch, reason, queue):
    print(f"#{number}: the merge failed, see the comment on the pull request")
    # /do reads this comment: "claude:error" makes it the handoff.
    gh("pr", "comment", number, "--repo", REPO, "--body-file", "-", input=(
        "<!-- claude:error -->\nThe merge of this approved pull request failed:"
        f"\n\n```\n{str(reason).strip()[-2000:]}\n```\n"))
    if (issue := issue_of(branch)) is not None:
        (queue / f"reply-{issue}").touch()


def left_to_batch(number, queue, reply):
    """Whether the issue is a Bug of the batch. It then gets no session of its own."""
    issue = json.loads(gh("api", f"repos/{REPO}/issues/{number}"))
    status = (issue.get("status") or {}).get("id", BACKLOG)
    # In the backlog, /do only replies to a comment.
    if ((issue["type"] or {}).get("name") != "Bug" or issue["state"] != "open"
            or issue.get("parent_issue_url") or status == BACKLOG):
        return False
    branches = [p["headRefName"] for p in own_pulls("open", "headRefName")]
    if any(issue_of(branch) == int(number) for branch in branches):
        return False
    # One batch at a time: remove_worktree() starts the next one.
    opened = any(re.fullmatch(BUGS_BRANCH, b) for b in branches)
    if status == TODO and opened:
        print(f"#{number}: waits until the open pull request of the Bugs is closed")
    else:
        (queue / ("reply-bugs" if reply else "bugs")).touch()
        print(f"#{number}: left to the batch of Bugs")
    return True


def bugs_wait():
    """Whether a Bug waits for the next batch."""
    data = json.loads(gh("api", "graphql", "-F", f"query=@{FIND_BUGS}"))
    return any((bug["status"] or {}).get("name") in ("Todo", "In progress")
               and not bug["parent"]
               and not bug["closedByPullRequestsReferences"]["nodes"]
               for bug in data["data"]["repository"]["issues"]["nodes"])


def remove_worktree(number, clone, queue):
    pr = view(number)
    if pr["state"] == "OPEN" or pr["isCrossRepository"]:
        print(f"#{number}: worktree kept: the pull request is open or from a fork")
        return
    if re.fullmatch(BUGS_BRANCH, pr["headRefName"]) and bugs_wait():
        (queue / "bugs").touch()
    # Also after a merge or a close by hand: all closed pull requests come here.
    # Without a merge, the waiting approvals get a comment that is up to date.
    if feature := feature_of(pr["headRefName"]):
        # The pull requests that are stacked on it follow its code. Without a
        # merge its branch stays, and so does their base.
        if pr["state"] == "MERGED":
            for p in own_pulls("open", "baseRefName", "--base", pr["headRefName"]):
                retarget(p["number"], pr["baseRefName"])
        resume(number, feature, queue)
    listing = subprocess.run(
        ["git", "-C", clone, "worktree", "list", "--porcelain"],
        check=True, stdout=subprocess.PIPE, text=True, timeout=60,
    ).stdout
    # The first block is the main working tree: never touch it.
    for block in listing.strip().split("\n\n")[1:]:
        fields = dict(line.partition(" ")[::2] for line in block.splitlines())
        if fields.get("branch") != f"refs/heads/{pr['headRefName']}":
            continue
        path = fields["worktree"]
        if fields["HEAD"] != pr["headRefOid"]:
            print(f"#{number}: kept {path}: HEAD is not the last commit of the pull request")
            return
        # Without --force, git refuses changes that are not committed. The option
        # makes sure that it sees untracked files, whatever the user configured.
        result = subprocess.run(
            ["git", "-C", clone, "-c", "status.showUntrackedFiles=normal",
             "worktree", "remove", path],
            stderr=subprocess.PIPE, text=True, timeout=300,
        )
        if result.returncode:
            print(f"#{number}: kept {path}: {result.stderr.strip()}")
        else:
            print(f"#{number}: removed {path}")


def needs_plan(number):
    """Whether the issue is a Feature without a pull request: /do then plans it."""
    if gh("api", f"repos/{REPO}/issues/{number}", "--jq", ".type.name").strip() != "Feature":
        return False
    branches = (re.fullmatch(FEATURE_BRANCH, p["headRefName"])
                for p in own_pulls("all", "headRefName"))
    return not any(m and m[1] == number for m in branches)


def work_of_issue(number):
    """What a session of the issue works on. Two sessions with the same work would
    use the same branch: the one of the Feature, for an issue with a parent."""
    if number == "bugs":
        return number
    issue = json.loads(gh("api", f"repos/{REPO}/issues/{number}"))
    parent = issue.get("parent_issue_url")
    return parent.rsplit("/", 1)[-1] if parent else number


def work_of_pull(number):
    branch = view(number)["headRefName"]
    if task := re.fullmatch(TASK_BRANCH, branch):
        return task[1]
    return work_of_issue(str(issue_of(branch)))


def start_session(number, clone, pull):
    check_token()
    # The orchestrator follows a procedure. The planning needs the best model.
    model = "opus" if number != "bugs" and needs_plan(number) else "sonnet"
    # Fast-forward the current branch of the clone, usually main. Not under a
    # session that runs: it reads its scripts from there.
    if pull:
        subprocess.run(["git", "-C", clone, "pull", "--ff-only"], check=True, timeout=300)
    session_id = str(uuid.uuid4())
    print(f"#{number}: start session {session_id} with {model}", flush=True)
    return subprocess.Popen(
        ["claude", "-p", f"/do {number}", "--permission-mode", "auto",
         "--session-id", session_id, "--model", model],
        cwd=clone, stdin=subprocess.DEVNULL)


def reap(running, failed):
    """Forget the sessions that ended, and stop those that run for too long."""
    for lane, (process, name, _, deadline) in list(running.items()):
        if process.poll() is None:
            if time.monotonic() < deadline:
                continue
            process.kill()
            process.wait()
        if process.returncode:
            print(f"{name}: failed: claude exited with {process.returncode}",
                  file=sys.stderr, flush=True)
            failed.append(name)
        del running[lane]


def main():
    queue = Path(os.environ["USDEED_HOOK_QUEUE"])
    clone = os.environ["USDEED_HOOK_CLONE"]
    # The PATH of a systemd user service does not have claude.
    os.environ["PATH"] += os.pathsep + os.path.expanduser("~/.local/bin")
    os.environ["USDEED_BACKGROUND"] = "1"
    # "claude -p" stops the agents 10 minutes after the last turn. 0 waits for them,
    # and SESSION_TIMEOUT still stops a session that hangs.
    os.environ["CLAUDE_CODE_PRINT_BG_WAIT_CEILING_MS"] = "0"
    os.environ["GIT_TERMINAL_PROMPT"] = "0"
    os.environ.pop("USDEED_HOOK_SECRET", None)

    queue.mkdir(parents=True, exist_ok=True)
    failed = []
    # At most one session in each lane: (process, entry, work, deadline).
    running = {}
    # The work of the entries that wait, so that GitHub is asked only once.
    works = {}
    # List again after each entry: events arrive during a session.
    # "remove-" first: it can queue a merge that must run before the sessions.
    # Then the merges. "bugs" last: the Bugs wait until there is no other work.
    while True:
        reap(running, failed)
        for entry in sorted(queue.iterdir(), key=lambda p: (
                p.name == "bugs", not p.name.startswith("remove-"),
                not p.name.startswith("merge-"), p.lstat().st_mtime_ns)):
            name = entry.name
            match = re.fullmatch(r"(merge-|remove-|reply-)?([0-9]+)|(reply-)?bugs", name)
            if not (match and entry.is_file() and not entry.is_symlink()):
                # Anything left here starts the service again for ever. Do not
                # delete it: the path of the queue can be wrong.
                rejected = Path(f"{queue}.rejected")
                rejected.mkdir(exist_ok=True)
                shutil.move(entry, rejected / f"{name}.{time.time_ns()}")
                print(f"moved a strange entry to {rejected}", flush=True)
                break
            kind = match[1] or match[3]
            number = match[2] or "bugs"
            lane = {None: "normal", "reply-": "reply"}.get(kind)
            if lane in running:
                continue
            # Also when the other work waits for its branch.
            if name == "bugs" and any(p.name.isdigit() for p in queue.iterdir()):
                continue
            removed = False
            try:
                # Without a session, nothing can be in the way.
                if running:
                    if name not in works:
                        works[name] = (work_of_issue if lane else work_of_pull)(number)
                    if works[name] in (work for _, _, work, _ in running.values()):
                        continue
                # Remove first: an entry that fails must not loop.
                entry.unlink()
                removed = True
                if kind == "merge-":
                    merge(number, queue)
                elif kind == "remove-":
                    remove_worktree(number, clone, queue)
                elif number == "bugs" or not left_to_batch(number, queue, lane == "reply"):
                    work = work_of_issue(number)
                    process = start_session(number, clone, pull=not running)
                    running[lane] = (process, name, work,
                                     time.monotonic() + SESSION_TIMEOUT)
            except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
                # Once removed, a file with this name is a new event: keep it.
                if not removed:
                    entry.unlink(missing_ok=True)
                print(f"{name}: failed: {error}", file=sys.stderr, flush=True)
                failed.append(name)
            works.pop(name, None)
            sys.stdout.flush()
            break
        else:
            # Nothing can start now.
            if not running:
                break
            time.sleep(POLL)

    if failed:
        # The alert has the last lines of the journal: end with what to do.
        files = " ".join(str(queue / n) for n in failed)
        sys.exit(f"failed: {' '.join(failed)}. To try again: touch {files}")


if __name__ == "__main__":
    main()
