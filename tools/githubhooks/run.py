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

from enqueue import FEATURE_BRANCH, REPO, issue_of

BOT = "charlesfleche-bot"
USER = "charlesfleche"
SESSION_TIMEOUT = 6 * 60 * 60  # seconds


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


def view(number):
    return json.loads(gh(
        "pr", "view", number, "--repo", REPO, "--json",
        "state,isDraft,isCrossRepository,baseRefName,headRefName,headRefOid"))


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


def remove_worktree(number, clone):
    pr = view(number)
    if pr["state"] == "OPEN" or pr["isCrossRepository"]:
        print(f"#{number}: worktree kept: the pull request is open or from a fork")
        return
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
    while entries := sorted(queue.iterdir(), key=lambda p: p.lstat().st_mtime_ns):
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
                remove_worktree(number, clone)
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
