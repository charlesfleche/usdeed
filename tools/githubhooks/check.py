#!/usr/bin/env python3
"""Check the hook: a real webhook on a local port, a fake gh and a fake claude."""

import hashlib
import hmac
import json
import os
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = "charlesfleche/usdeed"
SECRET = "check-secret"
CANARY = "canary-$(touch pwned)`'\"\\ é"  # text of a payload, never logged

# The pull requests of the fake gh: number, branch, comes from a fork.
PULLS = {
    201: ("dev/3-x/8-y", False),
    202: ("9-fix", False),
    203: ("dev/3-x/main", False),
    204: ("patch-1", False),
    205: ("dev/66-x/main", True),
}

FAKE_GH = f"""#!/usr/bin/python3
import json, os, sys, time
if sys.argv[1] == "api":
    print(os.environ["GH_TOKEN"].removeprefix("token-of-"))
else:
    pulls = {PULLS!r}
    number = int(sys.argv[3])
    if number == 207:
        time.sleep(30)
    if number not in pulls:
        sys.exit("fake gh: no such pull request")
    branch, fork = pulls[number]
    print(json.dumps({{"headRefName": branch, "isCrossRepository": fork}}))
"""

# Issue 7 fails. An event for issue 3 arrives during its first session.
FAKE_CLAUDE = """#!/usr/bin/python3
import json, os, subprocess, sys
from pathlib import Path
number = sys.argv[2].split()[1]
head = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
with open(os.environ["CALLS"], "a") as calls:
    print(json.dumps({"number": number, "args": sys.argv[1:], "cwd": os.getcwd(),
        "head": head, "background": os.environ.get("USDEED_BACKGROUND"),
        "secret": "USDEED_HOOK_SECRET" in os.environ}), file=calls)
once = Path(os.environ["CALLS"] + ".once")
if number == "3" and not once.exists():
    once.touch()
    (Path(os.environ["USDEED_HOOK_QUEUE"]) / "3").touch()
sys.exit(number == "7")
"""


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def start_webhook(env, log):
    port = free_port()
    server = subprocess.Popen(
        ["webhook", "-verbose", "-template", "-hooks", "hooks.json",
         "-ip", "127.0.0.1", "-port", str(port)],
        cwd=HERE, env=env, stdout=log, stderr=log,
    )
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", port), 0.1).close()
            return server, f"http://127.0.0.1:{port}/hooks/usdeed"
        except OSError:
            time.sleep(0.05)
    server.kill()
    raise SystemExit("webhook did not start")


def post(url, event, payload, secret=SECRET):
    body = json.dumps(payload).encode()
    signature = hmac.new(secret.encode(), body, hashlib.sha256).hexdigest()
    request = urllib.request.Request(url, body, {
        "Content-Type": "application/json",
        "X-GitHub-Event": event,
        "X-Hub-Signature-256": f"sha256={signature}",
    })
    try:
        with urllib.request.urlopen(request, timeout=10) as response:
            return response.status, response.read().decode()
    except urllib.error.HTTPError as error:
        return error.code, error.read().decode()


def payload(action, sender="charlesfleche", **fields):
    return {"action": action, "sender": {"login": sender},
            "repository": {"full_name": REPO}, **fields}


def status(number, status_id, **kwargs):
    return "issues", payload(
        "status_changed", issue={"number": number, "title": CANARY},
        status={"id": status_id, "name": CANARY, "category": "started"}, **kwargs)


def comment(number, body=CANARY, pull=False, **kwargs):
    issue = {"number": number, **({"pull_request": {}} if pull else {})}
    return "issue_comment", payload(
        "created", issue=issue, comment={"body": body}, **kwargs)


def pull(number, branch, repo=REPO, base="dev/3-x/main", merged=None, body=None):
    pr = {"number": number, "merged": merged, "base": {"ref": base},
          "body": CANARY * 5000,  # larger than one argument of a command can be
          "head": {"ref": branch, "repo": repo and {"full_name": repo}}}
    if merged is None:
        return "pull_request_review", payload(
            "submitted", pull_request=pr, review={"body": body})
    return "pull_request", payload("closed", pull_request=pr)


NO_RULE = "Hook rules were not satisfied"
FORK = "stranger/usdeed"
# (name, event and payload, HTTP status, text of the response)
EVENTS = [
    ("In progress", status(101, 4), 200, "queued #101"),
    ("other status", status(60, 1), 200, "not In progress"),
    ("no status.id", ("issues", payload("status_changed", issue={"number": 61})),
     500, "no integer status.id"),
    ("new issue", ("issues", payload("opened", issue={"number": 62})), 200, NO_RULE),
    ("comment", comment(102), 200, "queued #102"),
    ("same issue again", comment(102), 200, "queued #102"),
    ("Claude comment", comment(63, "<!-- claude:end 1 -->"), 200, "Claude wrote"),
    ("other sender", comment(64, sender="stranger"), 200, NO_RULE),
    ("inline comment", ("pull_request_review_comment", payload("created")),
     200, NO_RULE),
    ("comment on Task PR", comment(201, pull=True), 200, "queued #8"),
    ("comment on Bug PR", comment(202, pull=True), 200, "queued #9"),
    ("comment on Feature PR", comment(203, pull=True), 200, "queued #3"),
    ("comment on other branch", comment(204, pull=True), 200, "matches no pattern"),
    ("comment on fork PR", comment(205, pull=True), 200, "from a fork"),
    ("gh fails", comment(206, pull=True), 500, "exit status"),
    ("gh is too slow", comment(207, pull=True), 500, "timed out"),
    ("review", pull(301, "dev/3-x/11-y"), 200, "queued #11"),
    ("review with text", pull(302, "12-fix", body=CANARY), 200, "queued #12"),
    ("Claude review", pull(303, "65-fix", body="<!-- claude:reply 1 -->"),
     200, "Claude wrote"),
    ("review on fork PR", pull(304, "dev/67-x/main", repo=FORK), 200, "from a fork"),
    ("review, deleted fork", pull(305, "68-x", repo=None), 200, "from a fork"),
    ("Task merged", pull(306, "dev/4-x/69-y", merged=True), 200, "queued #4"),
    ("closed, not merged", pull(307, "dev/70-x/71-y", merged=False),
     200, "without a merge"),
    ("Feature merged", pull(308, "dev/72-x/main", base="main", merged=True),
     200, "into main"),
    ("Bug merged", pull(309, "73-fix", base="main", merged=True), 200, "into main"),
    ("fork merged", pull(310, "dev/74-x/75-y", repo=FORK, merged=True),
     200, "from a fork"),
]
QUEUED = {"101", "102", "8", "9", "3", "11", "12", "4"}


def check_hook(tmp, env):
    queue = tmp / "queue"
    env = {**env, "USDEED_HOOK_QUEUE": str(queue), "USDEED_HOOK_SECRET": SECRET}
    with open(tmp / "webhook.log", "w+") as log:
        server, url = start_webhook(env, log)
        try:
            with ThreadPoolExecutor(len(EVENTS)) as pool:
                responses = pool.map(lambda e: post(url, *e[1]), EVENTS)
                for (name, _, code, text), got in zip(EVENTS, responses):
                    assert got[0] == code and text in got[1], (name, got)
            code, text = post(url, *comment(76), secret="wrong")
            assert code == 500 and "queued" not in text, (code, text)
            assert {p.name for p in queue.iterdir()} == QUEUED, list(queue.iterdir())
        finally:
            server.terminate()
            server.wait()
        log.seek(0)
        logged = log.read()
        assert "queued #101" in logged
        assert "canary" not in logged and SECRET not in logged, logged

    # Without a secret, nothing gets in, also with a signature of the empty key.
    env = {**env, "USDEED_HOOK_SECRET": "", "USDEED_HOOK_QUEUE": str(tmp / "empty")}
    with open(tmp / "empty.log", "w") as log:
        server, url = start_webhook(env, log)
        try:
            code, text = post(url, *comment(77), secret="")
            assert code != 200 and not (tmp / "empty").exists(), (code, text)
        finally:
            server.terminate()
            server.wait()


def git(*args):
    return subprocess.run(
        ["git", "-c", "user.name=check", "-c", "user.email=check@invalid", *args],
        check=True, capture_output=True, text=True,
    ).stdout.strip()


def check_run(tmp, env, numbers, token="token-of-charlesfleche-bot",
              diverged=False, strange=False):
    """Run run.py on a new queue and a clone that is one commit behind."""
    tmp.mkdir()
    origin, clone, queue = tmp / "origin", tmp / "clone", tmp / "queue"
    git("init", "-qb", "main", str(origin))
    git("-C", str(origin), "commit", "-qm", "1", "--allow-empty")
    git("clone", "-q", str(origin), str(clone))
    git("-C", str(origin), "commit", "-qm", "2", "--allow-empty")
    if diverged:
        git("-C", str(clone), "commit", "-qm", "local", "--allow-empty")
    queue.mkdir()
    for age, number in enumerate(numbers):
        (queue / number).touch()
        os.utime(queue / number, (age, age))
    if strange:
        (queue / ".tmp").touch()
        (queue / "55").mkdir()
        (queue / "56").symlink_to("nowhere")
    env = {**env, "USDEED_HOOK_QUEUE": str(queue), "USDEED_HOOK_CLONE": str(clone),
           "USDEED_HOOK_SECRET": SECRET, "CALLS": str(tmp / "calls"),
           "GH_TOKEN": token}
    result = subprocess.run(
        [HERE / "run.py"], env=env, capture_output=True, text=True, timeout=20)
    output = result.stdout + result.stderr
    assert not list(queue.iterdir()), output
    assert not token or token not in output, output
    calls = tmp / "calls"
    calls = [json.loads(l) for l in calls.read_text().splitlines()] if calls.exists() else []
    return result.returncode, output, calls, git("-C", str(origin), "rev-parse", "HEAD")


def check_sessions(tmp, env):
    code, output, calls, head = check_run(tmp / "ok", env, ["5", "7", "6"], strange=True)
    assert code != 0 and f"touch {tmp}/ok/queue/7" in output, output
    assert [c["number"] for c in calls] == ["5", "7", "6"], output
    assert calls[0]["args"][:5] == [
        "-p", "/do 5", "--permission-mode", "auto", "--session-id"], calls[0]
    assert calls[0]["args"][5] in output, output
    assert calls[0]["cwd"] == str(tmp / "ok" / "clone"), calls[0]
    assert calls[0]["head"] == head, "the clone is not up to date"
    assert calls[0]["background"] == "1" and not calls[0]["secret"], calls[0]
    assert len(list((tmp / "ok" / "queue.rejected").iterdir())) == 3, output


def check_new_event(tmp, env):
    code, output, calls, _ = check_run(tmp / "again", env, ["3"])
    assert code == 0 and [c["number"] for c in calls] == ["3", "3"], output


def check_refusals(tmp, env):
    for name, message, options in [
        ("human", "not of charlesfleche-bot", {"token": "token-of-charlesfleche"}),
        ("unset", "GH_TOKEN is not set", {"token": ""}),
        ("diverged", "fast-forward", {"diverged": True}),
    ]:
        code, output, calls, _ = check_run(tmp / name, env, ["5"], **options)
        assert code != 0 and message in output and not calls, (name, output)


def main():
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / "bin").mkdir()
        for name, text in [("gh", FAKE_GH), ("claude", FAKE_CLAUDE)]:
            (tmp / "bin" / name).write_text(text)
            (tmp / "bin" / name).chmod(0o755)
        # The short PATH of systemd. HOME hides the real claude and git config.
        env = {"PATH": f"{tmp}/bin:/usr/bin:/bin", "HOME": str(tmp),
               "GIT_CONFIG_NOSYSTEM": "1", "LANG": "C"}
        with ThreadPoolExecutor() as pool:
            checks = [check_hook, check_sessions, check_new_event, check_refusals]
            for future in [pool.submit(check, tmp, env) for check in checks]:
                future.result()
    print("ok")


if __name__ == "__main__":
    main()
