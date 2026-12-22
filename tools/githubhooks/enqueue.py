#!/usr/bin/env python3
"""Change a GitHub event into a file named after an issue, in the queue folder.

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
IN_PROGRESS = 4  # Match the id: the name can change, "In review" can share the category.


def ignore(reason):
    print(f"ignored: {reason}")
    sys.exit(0)


def from_branch(pr, branch, merged=False):
    """The issue of a pull request, from its branch name."""
    if m := re.fullmatch(r"dev/([0-9]+)-[^/]+/main", branch):
        if not merged:
            return m[1]
    elif m := re.fullmatch(r"dev/([0-9]+)-[^/]+/([0-9]+)-[^/]+", branch):
        return m[1] if merged else m[2]
    elif m := re.fullmatch(r"([0-9]+)-[^/]+", branch):
        if not merged:
            return m[1]
    else:
        ignore(f"the branch of pull request #{pr} matches no pattern")
    ignore(f"the merge of pull request #{pr} is not the merge of a Task")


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


def issue_number(event, payload):
    if event == "issues":
        status = payload.get("status")
        if not isinstance(status, dict) or not isinstance(status.get("id"), int):
            sys.exit("error: the status_changed payload has no integer status.id")
        if status["id"] != IN_PROGRESS:
            ignore("the new status is not In progress")
        return payload["issue"]["number"]

    if event == "issue_comment":
        check_marker(payload["comment"]["body"])
        issue = payload["issue"]
        if "pull_request" not in issue:
            return issue["number"]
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
        return from_branch(number, pr["headRefName"])

    pr = payload["pull_request"]
    number = int(pr["number"])
    if event == "pull_request_review":
        check_marker(payload["review"]["body"])
        return from_branch(number, own_branch(payload))

    if event == "pull_request":
        if pr["merged"] is not True:
            ignore(f"pull request #{number} is closed without a merge")
        if pr["base"]["ref"] == "main":
            ignore(f"pull request #{number} is merged into main")
        return from_branch(number, own_branch(payload), merged=True)

    ignore("unknown event")


def main():
    payload = json.loads(Path(os.environ["USDEED_HOOK_PAYLOAD"]).read_bytes())
    number = int(issue_number(os.environ["USDEED_HOOK_EVENT"], payload))
    queue = Path(os.environ["USDEED_HOOK_QUEUE"])
    queue.mkdir(parents=True, exist_ok=True)
    # An empty file: its creation is atomic, and leaves no temporary file.
    (queue / str(number)).touch()
    print(f"queued #{number}")


if __name__ == "__main__":
    main()
