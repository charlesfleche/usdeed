#!/usr/bin/env python3
"""Do the entries of the queue folder, one at a time.

`<issue>` starts a Claude session. `merge-<pr>` merges an approved pull request.
`remove-<pr>` removes the worktree of a closed pull request.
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

from enqueue import FEATURE_BRANCH, REPO, TASK_BRANCH, issue_of

BOT = "charlesfleche-bot"
USER = "charlesfleche"
SESSION_TIMEOUT = 6 * 60 * 60  # seconds
# The types of the Angular convention, the default of semantic-release.
TYPES = ("build", "chore", "ci", "docs", "feat", "fix", "perf", "refactor", "revert",
         "style", "test")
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
    # No regular expression: the title is text from GitHub.
    head, _, description = title.partition(": ")
    kind, paren, scope = head.removesuffix("!").partition("(")
    return bool(description.strip()) and kind in TYPES and (
        not paren or (len(scope) > 1 and scope.find(")") == len(scope) - 1))


def view(number):
    return json.loads(gh(
        "pr", "view", number, "--repo", REPO, "--json",
        "state,isDraft,isCrossRepository,baseRefName,headRefName,headRefOid,title"))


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


def own_pulls(base, state, fields):
    """The pull requests to base, drafts too, without those of forks."""
    pulls = json.loads(gh(
        "pr", "list", "--repo", REPO, "--base", base, "--state", state,
        "--limit", "500", "--json", f"number,headRefOid,isCrossRepository,{fields}"))
    return [p for p in pulls if not p["isCrossRepository"]]


def blocker(number, branch, base, sha):
    """The pull request of another branch that is not merged, but that sha has
    commits of, if any."""
    branches = {}
    for pr in sorted(own_pulls(base, "all", "headRefName,state"),
                     key=lambda p: p["number"]):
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


def open_tasks(feature, branch):
    """The open Tasks and Bugs of the Feature without a merged or closed pull request."""
    owner, name = REPO.split("/")
    data = json.loads(gh(
        "api", "graphql", "-f", f"query={SUB_ISSUES}", "-f", f"owner={owner}",
        "-f", f"name={name}", "-F", f"number={feature}"))
    # By branch name: GitHub links no issue to a pull request to a Feature branch.
    pulls = json.loads(gh(
        "pr", "list", "--repo", REPO, "--base", branch, "--state", "all",
        "--limit", "500", "--json", "headRefName,state,isCrossRepository"))
    states = {}
    for p in pulls:
        task = re.fullmatch(TASK_BRANCH, p["headRefName"])
        if task and not p["isCrossRepository"]:
            states.setdefault(int(task[2]), set()).add(p["state"])
    return sorted(
        i["number"] for i in data["data"]["repository"]["issue"]["subIssues"]["nodes"]
        if i["state"] == "OPEN" and (i["issueType"] or {}).get("name") in ("Task", "Bug")
        and (i["number"] not in states or "OPEN" in states[i["number"]]))


def waiting_marker(number):
    return f"<!-- claude:waiting {number} -->"


def resume(number, base, queue):
    """Queue the approvals that waited for the closed pull request."""
    marker = waiting_marker(number)
    # shortcut: gh gives only the first 100 comments, paginate if a Task gets more.
    for pr in own_pulls(base, "open", "comments"):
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
    feature = re.fullmatch(FEATURE_BRANCH, pr["baseRefName"])
    # The approval can be old: check the pull request again.
    if (pr["state"] != "OPEN" or pr["isDraft"] or pr["isCrossRepository"]
            or not (feature or pr["baseRefName"] == "main")):
        print(f"#{number}: not merged: closed, a draft, a fork, or another base")
        return
    review = approval(number)
    if not review:
        print(f"#{number}: not merged: the approval does not hold anymore")
        return
    if feature and (other := blocker(
            number, pr["headRefName"], pr["baseRefName"], review["commit_id"])):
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
    if whole and (tasks := open_tasks(int(whole[1]), pr["headRefName"])):
        names = ", ".join(f"#{task}" for task in tasks)
        print(f"#{number}: not merged: open Tasks: {names}")
        gh("pr", "comment", number, "--repo", REPO, "--body-file", "-", input=(
            f"{waiting_marker(tasks[0])}\nNot merged: the Feature has open Tasks:"
            f" {names}. Do them (set their status to \"Todo\"), or close their"
            " issues. Then approve this pull request again.\n"))
        return
    # The squash takes the commit title on main from the title, except for a branch
    # with one commit. The versions will come from these commit titles.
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
    try:
        gh("pr", "merge", number, "--repo", REPO,
           "--merge" if feature else "--squash",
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
        (queue / str(issue)).touch()


def report_failure(number, branch, reason, queue):
    print(f"#{number}: the merge failed, see the comment on the pull request")
    # /do reads this comment: "claude:error" makes it the handoff.
    gh("pr", "comment", number, "--repo", REPO, "--body-file", "-", input=(
        "<!-- claude:error -->\nThe merge of this approved pull request failed:"
        f"\n\n```\n{str(reason).strip()[-2000:]}\n```\n"))
    if (issue := issue_of(branch)) is not None:
        (queue / str(issue)).touch()


def remove_worktree(number, clone, queue):
    pr = view(number)
    if pr["state"] == "OPEN" or pr["isCrossRepository"]:
        print(f"#{number}: worktree kept: the pull request is open or from a fork")
        return
    # Also after a merge or a close by hand: all closed pull requests come here.
    # Without a merge, the waiting approvals get a comment that is up to date.
    if re.fullmatch(FEATURE_BRANCH, pr["baseRefName"]):
        resume(number, pr["baseRefName"], queue)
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


def session(number, clone):
    check_token()
    # Fast-forward the current branch of the clone, usually main.
    subprocess.run(["git", "-C", clone, "pull", "--ff-only"], check=True, timeout=300)
    session_id = str(uuid.uuid4())
    print(f"#{number}: start session {session_id}", flush=True)
    subprocess.run(
        ["claude", "-p", f"/do {number}", "--permission-mode", "auto",
         "--session-id", session_id],
        cwd=clone, stdin=subprocess.DEVNULL, check=True, timeout=SESSION_TIMEOUT,
    )


def main():
    queue = Path(os.environ["USDEED_HOOK_QUEUE"])
    clone = os.environ["USDEED_HOOK_CLONE"]
    # The PATH of a systemd user service does not have claude.
    os.environ["PATH"] += os.pathsep + os.path.expanduser("~/.local/bin")
    os.environ["USDEED_BACKGROUND"] = "1"
    os.environ["GIT_TERMINAL_PROMPT"] = "0"
    os.environ.pop("USDEED_HOOK_SECRET", None)

    queue.mkdir(parents=True, exist_ok=True)
    failed = []
    # List again after each session: events arrive during a session.
    # "remove-" first: it can queue a merge that must run before the sessions.
    while entries := sorted(queue.iterdir(), key=lambda p: (
            not p.name.startswith("remove-"), p.lstat().st_mtime_ns)):
        entry = entries[0]
        name = entry.name
        match = re.fullmatch(r"(merge-|remove-)?([0-9]+)", name)
        if not (match and entry.is_file() and not entry.is_symlink()):
            # Anything left here starts the service again for ever. Do not
            # delete it: the path of the queue can be wrong.
            rejected = Path(f"{queue}.rejected")
            rejected.mkdir(exist_ok=True)
            shutil.move(entry, rejected / f"{name}.{time.time_ns()}")
            print(f"moved a strange entry to {rejected}", flush=True)
            continue
        # Remove first: an entry that fails must not loop.
        entry.unlink()
        kind, number = match.groups()
        try:
            if kind == "merge-":
                merge(number, queue)
            elif kind == "remove-":
                remove_worktree(number, clone, queue)
            else:
                session(number, clone)
        except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
            print(f"{name}: failed: {error}", file=sys.stderr, flush=True)
            failed.append(name)
        sys.stdout.flush()

    if failed:
        # The alert has the last lines of the journal: end with what to do.
        files = " ".join(str(queue / n) for n in failed)
        sys.exit(f"failed: {' '.join(failed)}. To try again: touch {files}")


if __name__ == "__main__":
    main()
