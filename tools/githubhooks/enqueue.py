#!/usr/bin/env python3
"""Change a GitHub event into files in the queue folder.

A file is named after an issue (`<issue>`), after the batch of Bugs (`bugs`), or
after work on a pull request (`merge-<pr>`, `remove-<pr>` for its worktree).
A comment or a review queues `reply-<issue>` or `reply-bugs`: it does not wait
for the other sessions.

hooks.json already checked the signature, the sender, the event and the action.
The output goes to the webhook log and to the delivery page of GitHub: never
print text of the payload.
"""

import json
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = "charlesfleche/usdeed"
TODO = 3  # Match the id: the name can change, other statuses can share the category.
FEATURE_BRANCH = r"dev/([0-9]+)-[^/]+/main"
TASK_BRANCH = r"dev/([0-9]+)-[^/]+/([0-9]+)-[^/]+"
BUGS_BRANCH = r"bugs/[^/]+"  # one pull request for many Bugs


def ignore(reason):
    print(f"ignored: {reason}")
    sys.exit(0)


def issue_of(branch):
    """The argument of /do for a pull request, from its branch name: its issue, or
    "bugs". None if no pattern fits."""
    if re.fullmatch(BUGS_BRANCH, branch):
        return "bugs"
    m = re.fullmatch(FEATURE_BRANCH, branch) or re.fullmatch(
        r"(?:dev/[0-9]+-[^/]+/)?([0-9]+)-[^/]+", branch)
    return m and int(m[1])


def from_branch(pr, branch):
    issue = issue_of(branch)
    if issue is None:
        ignore(f"the branch of pull request #{pr} matches no pattern")
    return issue


def own_branch(payload):
    # A fork can use the same branch names as ours.
    pr = payload["pull_request"]
    head = pr["head"]["repo"]  # null when the fork is deleted
    if not head or head["full_name"] != payload["repository"]["full_name"]:
        ignore(f"pull request #{int(pr['number'])} comes from a fork")
    return pr["head"]["ref"]


def check_marker(body):
    if (body or "").startswith("<!-- claude:"):
        ignore("Claude wrote this text")


def entries(event, payload):
    if event == "issues":
        status = payload.get("status")
        if not isinstance(status, dict) or not isinstance(status.get("id"), int):
            sys.exit("error: the status_changed payload has no integer status.id")
        if status["id"] != TODO:
            ignore("the new status is not Todo")
        return [int(payload["issue"]["number"])]

    if event == "issue_comment":
        check_marker(payload["comment"]["body"])
        issue = payload["issue"]
        if "pull_request" not in issue:
            return [f"reply-{int(issue['number'])}"]
        number = int(issue["number"])
        # The timeout is below the 10 s that GitHub waits, so a failure shows there.
        pr = json.loads(
            subprocess.run(
                ["gh", "pr", "view", str(number), "--repo", REPO,
                 "--json", "headRefName,isCrossRepository"],
                check=True, stdout=subprocess.PIPE, timeout=5,
            ).stdout
        )
        if pr["isCrossRepository"]:
            ignore(f"pull request #{number} comes from a fork")
        return [f"reply-{from_branch(number, pr['headRefName'])}"]

    pr = payload["pull_request"]
    number = int(pr["number"])
    if event == "pull_request_review":
        check_marker(payload["review"]["body"])
        branch = own_branch(payload)
        if payload["review"]["state"] != "approved":
            return [f"reply-{from_branch(number, branch)}"]
        if pr["draft"]:
            ignore(f"pull request #{number} is a draft")
        base = pr["base"]["ref"]
        # A Task branch is the base of a stacked pull request: run.py checks it.
        if base != "main" and not (re.fullmatch(FEATURE_BRANCH, base)
                                   or re.fullmatch(TASK_BRANCH, base)):
            ignore(f"pull request #{number} has a base that the hook does not merge into")
        return [f"merge-{number}"]

    if event == "pull_request":
        task = re.fullmatch(TASK_BRANCH, own_branch(payload))
        names = [f"remove-{number}"]
        # A merge or a close by hand. run.py does this itself for its own merges.
        if task and pr["base"]["ref"] != "main":
            names.append(int(task[1]))
        return names

    ignore("unknown event")


def main():
    payload = json.loads(Path(os.environ["USDEED_HOOK_PAYLOAD"]).read_bytes())
    names = entries(os.environ["USDEED_HOOK_EVENT"], payload)
    queue = Path(os.environ["USDEED_HOOK_QUEUE"])
    queue.mkdir(parents=True, exist_ok=True)
    for name in names:
        # An empty file: its creation is atomic, and leaves no temporary file.
        (queue / str(name)).touch()
        print(f"queued #{name}" if isinstance(name, int) else f"queued {name}")


if __name__ == "__main__":
    main()
