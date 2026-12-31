#!/usr/bin/env python3
"""Check the hook: a real webhook on a local port, with fake commands."""

import hashlib
import hmac
import json
import os
import shutil
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from run import semantic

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
    208: ("bugs/2026-01-01", False),
}


def issue(kind="Task", status=3, parent=None):
    return {"type": kind and {"name": kind}, "state": "open", "status": {"id": status},
            "parent_issue_url": parent}


# The issues of the fake gh. The others are Tasks.
ISSUES = {
    "91": issue("Feature"), "92": issue("Feature"),
    # Todo, in progress, in review, in the backlog, in a Feature, no type.
    "93": issue("Bug"), "94": issue("Bug", 4), "95": issue("Bug", 8),
    "96": issue("Bug", 2), "97": issue("Bug", parent="url"), "98": issue(None),
    "99": issue("Bug"),
    # In the Feature 40.
    "43": issue(parent=f"https://api.github.com/repos/{REPO}/issues/40"),
}

FAKE_GH = f"""#!/usr/bin/python3
import json, os, sys, time
from pathlib import Path
args = sys.argv[1:]
if args[:2] == ["api", "user"]:
    print(os.environ["GH_TOKEN"].removeprefix("token-of-"))
elif args[0] == "api" and "/issues/" in args[1]:
    issue = {ISSUES!r}.get(args[1].split("/")[-1], {issue()!r})
    print((issue["type"] or {{}}).get("name") if "--jq" in args else json.dumps(issue))
elif any("find-bugs.graphql" in a for a in args):
    print(os.environ["BUGS"])
elif "PULLS_FILE" in os.environ:
    file = Path(os.environ["PULLS_FILE"])
    pulls = json.loads(file.read_text())
    stdin = sys.stdin.read() if "--body-file" in args else ""
    with open(f"{{file}}.calls", "a") as calls:
        print(json.dumps([*args, stdin]), file=calls)
    if args[:2] == ["api", "graphql"]:
        number = next(a for a in args if a.startswith("number="))[7:]
        tasks = next((p["tasks"] for p in pulls.values()
                      if "tasks" in p and p["headRefName"] == f"dev/{{number}}-x/main"), None)
        if tasks is None:
            sys.exit("fake gh: GraphQL error")
        nodes = [{{"number": n, "state": s, "issueType": {{"name": t}}}} for n, s, t in tasks]
        print(json.dumps(
            {{"data": {{"repository": {{"issue": {{"subIssues": {{"nodes": nodes}}}}}}}}}}))
    elif args[0] == "api" and "/compare/" in args[1]:
        base, sha = args[1].split("/compare/")[1].split("...")
        mine = next((p["commits"][:p["commits"].index(sha) + 1]
                     for p in pulls.values() if sha in p.get("commits", [])), [sha])
        merged = [c for p in pulls.values()
                  if p["state"] == "MERGED" and p["baseRefName"] == base
                  for c in p.get("commits", [])]
        print(json.dumps([{{"commits": [{{"sha": c}}]}} for c in mine if c not in merged]))
    elif args[0] == "api":
        parts = args[1].split("/")
        pr = pulls[parts[4]]
        inline = parts[-1] == "comments"
        print(json.dumps(pr.get("comments", []) if inline else [pr["reviews"]]))
    elif args[1] == "list":
        base = args[args.index("--base") + 1] if "--base" in args else None
        state = args[args.index("--state") + 1]
        print(json.dumps([
            {{"number": int(n), "headRefOid": p["headRefOid"],
              "isCrossRepository": p["isCrossRepository"],
              "headRefName": p["headRefName"], "state": p["state"],
              "baseRefName": p["baseRefName"],
              "title": "", "comments": p.get("thread", [])}}
            for n, p in pulls.items()
            if state in ("all", p["state"].lower()) and base in (None, p["baseRefName"])]))
    elif args[1] == "edit":
        pulls[args[2]]["baseRefName"] = args[args.index("--base") + 1]
        file.write_text(json.dumps(pulls))
    elif args[1] == "comment":
        pulls[args[2]].setdefault("thread", []).append(
            {{"author": {{"login": "charlesfleche-bot"}}, "body": stdin}})
        file.write_text(json.dumps(pulls))
    elif args[1] == "view":
        print(json.dumps(pulls[args[2]]))
    elif args[1] == "merge":
        if pulls[args[2]].get("fail"):
            sys.exit("fake gh: Pull request is not mergeable")
        pulls[args[2]]["state"] = "MERGED"
        file.write_text(json.dumps(pulls))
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
import json, os, subprocess, sys, time
from pathlib import Path
number = sys.argv[2].split()[1]
head = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
pulls = Path(os.environ.get("PULLS_FILE", "/nowhere"))
pulls = json.loads(pulls.read_text()) if pulls.exists() else {}
merged = sorted(n for n, p in pulls.items() if p["state"] == "MERGED")
with open(os.environ["CALLS"], "a") as calls:
    print(json.dumps({"number": number, "args": sys.argv[1:], "cwd": os.getcwd(),
        "head": head, "merged": merged, "background": os.environ.get("USDEED_BACKGROUND"),
        "secret": "USDEED_HOOK_SECRET" in os.environ,
        "ceiling": os.environ.get("CLAUDE_CODE_PRINT_BG_WAIT_CEILING_MS")}), file=calls)
once = Path(os.environ["CALLS"] + ".once")
if number == "3" and not once.exists():
    once.touch()
    (Path(os.environ["USDEED_HOOK_QUEUE"]) / "3").touch()
# A session that stays open: events arrive, and it waits for what runs beside it.
hold = os.environ.get("HOLD", "")
if number == hold.removeprefix("reply-") and not Path(os.environ["CALLS"] + ".waiting").exists():
    queue = Path(os.environ["USDEED_HOOK_QUEUE"])
    for name in os.environ["ADD"].split():
        (queue / name).touch()
        time.sleep(0.05)  # "Oldest first" needs different times.
    until = set(os.environ["UNTIL"].split())
    while until & {p.name for p in queue.iterdir()}:
        time.sleep(0.05)
    time.sleep(1.5)  # Time for what must not start to start.
    Path(os.environ["CALLS"] + ".waiting").write_text(
        " ".join(sorted(p.name for p in queue.iterdir())))
sys.exit(number == "7")
"""


FAKE_SYSTEMCTL = """#!/bin/sh
echo "$*" >> "$SYSTEMCTL_CALLS"
"""
NOTIFY = "--user start --no-block ntfy-failure@usdeed-event-lost.service"


def notified(file):
    return file.read_text().splitlines() if file.exists() else []


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def start_webhook(env, log, cwd=HERE):
    port = free_port()
    server = subprocess.Popen(
        ["webhook", "-verbose", "-template", "-hooks", "hooks.json",
         "-ip", "127.0.0.1", "-port", str(port)],
        cwd=cwd, env=env, stdout=log, stderr=log,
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


def pull(number, branch, repo=REPO, base="dev/3-x/main", merged=None, body=None,
         state="commented", draft=False):
    pr = {"number": number, "merged": merged, "base": {"ref": base}, "draft": draft,
          "body": CANARY * 5000,  # larger than one argument of a command can be
          "head": {"ref": branch, "repo": repo and {"full_name": repo}}}
    if merged is None:
        return "pull_request_review", payload(
            "submitted", pull_request=pr,
            review={"body": body, "state": state})
    return "pull_request", payload("closed", pull_request=pr)


NO_RULE = "Hook rules were not satisfied"
FORK = "stranger/usdeed"
# (name, event and payload, HTTP status, text of the response)
EVENTS = [
    ("Todo", status(101, 3), 200, "queued #101"),
    ("In progress", status(60, 4), 200, "not Todo"),
    ("no status.id", ("issues", payload("status_changed", issue={"number": 61})),
     500, "no integer status.id"),
    ("new issue", ("issues", payload("opened", issue={"number": 62})), 200, NO_RULE),
    ("comment", comment(102), 200, "queued reply-102"),
    ("same issue again", comment(102), 200, "queued reply-102"),
    ("Claude comment", comment(63, "<!-- claude:end 1 -->"), 200, "Claude wrote"),
    ("other sender", comment(64, sender="stranger"), 200, NO_RULE),
    ("inline comment", ("pull_request_review_comment", payload("created")),
     200, NO_RULE),
    ("comment on Task PR", comment(201, pull=True), 200, "queued reply-8"),
    ("comment on Bug PR", comment(202, pull=True), 200, "queued reply-9"),
    ("comment on Feature PR", comment(203, pull=True), 200, "queued reply-3"),
    ("comment on Bugs PR", comment(208, pull=True), 200, "queued reply-bugs"),
    ("comment on other branch", comment(204, pull=True), 200, "matches no pattern"),
    ("comment on fork PR", comment(205, pull=True), 200, "from a fork"),
    ("gh fails", comment(206, pull=True), 500, "exit status"),
    ("gh is too slow", comment(207, pull=True), 500, "timed out"),
    ("review", pull(301, "dev/3-x/11-y"), 200, "queued reply-11"),
    ("review with text", pull(302, "12-fix", body=CANARY), 200, "queued reply-12"),
    ("Claude review", pull(303, "65-fix", body="<!-- claude:reply 1 -->"),
     200, "Claude wrote"),
    ("review on fork PR", pull(304, "dev/67-x/main", repo=FORK), 200, "from a fork"),
    ("review, deleted fork", pull(305, "68-x", repo=None), 200, "from a fork"),
    ("changes requested", pull(311, "83-x", state="changes_requested"),
     200, "queued reply-83"),
    ("approval", pull(312, "dev/3-x/84-y", state="approved"),
     200, "queued merge-312"),
    ("approval, main", pull(313, "patch-1", base="main", state="approved"),
     200, "queued merge-313"),
    ("Claude approval",
     pull(314, "85-x", base="main", state="approved", body="<!-- claude:end -->"),
     200, "Claude wrote"),
    ("approval, draft",
     pull(315, "86-x", base="main", state="approved", draft=True), 200, "is a draft"),
    ("approval, fork",
     pull(316, "87-x", base="main", state="approved", repo=FORK), 200, "from a fork"),
    ("approval, other base",
     pull(317, "88-x", base="release", state="approved"), 200, "does not merge"),
    ("approval, stacked",
     pull(318, "dev/3-x/89-y", base="dev/3-x/84-y", state="approved"),
     200, "queued merge-318"),
    ("Task merged", pull(306, "dev/4-x/69-y", merged=True), 200, "queued #4"),
    ("Task closed, not merged", pull(307, "dev/70-x/71-y", merged=False),
     200, "queued #70"),
    ("Feature merged", pull(308, "dev/72-x/main", base="main", merged=True),
     200, "queued remove-308"),
    ("Bug merged", pull(309, "73-fix", base="main", merged=True),
     200, "queued remove-309"),
    ("fork merged", pull(310, "dev/74-x/75-y", repo=FORK, merged=True),
     200, "from a fork"),
]
QUEUED = {"101", "4", "70", "reply-bugs", "reply-102", "reply-8", "reply-9",
          "reply-3", "reply-11", "reply-12", "reply-83", "merge-312", "merge-313",
          "merge-318", "remove-306", "remove-307", "remove-308", "remove-309"}


def check_hook(tmp, env):
    queue, calls = tmp / "queue", tmp / "notified"
    env = {**env, "USDEED_HOOK_QUEUE": str(queue), "USDEED_HOOK_SECRET": SECRET,
           "USDEED_HOOK_CLONE": str(HERE.parents[1]), "SYSTEMCTL_CALLS": str(calls)}
    with open(tmp / "webhook.log", "w+") as log:
        server, url = start_webhook(env, log)
        try:
            with ThreadPoolExecutor(len(EVENTS)) as pool:
                responses = pool.map(lambda e: post(url, *e[1]), EVENTS)
                for (name, _, code, text), got in zip(EVENTS, responses):
                    assert got[0] == code and text in got[1], (name, got)
            # One for each accepted event that failed, with no other text.
            failed = [NOTIFY] * sum(code == 500 for _, _, code, _ in EVENTS)
            assert notified(calls) == failed, notified(calls)
            code, text = post(url, *comment(76), secret="wrong")
            assert code == 500 and "queued" not in text, (code, text)
            assert {p.name for p in queue.iterdir()} == QUEUED, list(queue.iterdir())
            assert notified(calls) == failed, notified(calls)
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
            assert notified(calls) == failed, notified(calls)
        finally:
            server.terminate()
            server.wait()


def check_lost_event(tmp, env):
    """The folder of the scripts is deleted and made again while webhook runs."""
    clone, calls = tmp / "moved", tmp / "moved.notified"
    scripts = clone / "tools" / "githubhooks"
    shutil.copytree(HERE, scripts)
    env = {**env, "USDEED_HOOK_QUEUE": str(tmp / "moved.queue"),
           "USDEED_HOOK_SECRET": SECRET, "USDEED_HOOK_CLONE": str(clone),
           "SYSTEMCTL_CALLS": str(calls)}
    with open(tmp / "moved.log", "w") as log:
        server, url = start_webhook(env, log, cwd=scripts)
        try:
            shutil.rmtree(scripts)
            code, text = post(url, *comment(78))
            assert code == 500 and "not found" in text, (code, text)
            assert notified(calls) == [NOTIFY], notified(calls)
            shutil.copytree(HERE, scripts)
            code, text = post(url, *comment(78))
            assert code == 200 and "queued reply-78" in text, (code, text)
            assert notified(calls) == [NOTIFY], notified(calls)
        finally:
            server.terminate()
            server.wait()


def git(*args):
    return subprocess.run(
        ["git", "-c", "user.name=check", "-c", "user.email=check@invalid", *args],
        check=True, capture_output=True, text=True,
    ).stdout.strip()


def check_run(tmp, env, numbers, token="token-of-charlesfleche-bot",
              diverged=False, strange=False, prepare=None):
    """Run run.py on a new queue and a clone that is one commit behind."""
    tmp.mkdir()
    origin, clone, queue = tmp / "origin", tmp / "clone", tmp / "queue"
    git("init", "-qb", "main", str(origin))
    (origin / ".gitignore").write_text("build/\n")
    git("-C", str(origin), "add", ".gitignore")
    git("-C", str(origin), "commit", "-qm", "1")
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
    if prepare:
        (tmp / "pulls").write_text(json.dumps(prepare(tmp, clone)))
        env["PULLS_FILE"] = str(tmp / "pulls")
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
    assert calls[0]["ceiling"] == "0", calls[0]
    assert len(list((tmp / "ok" / "queue.rejected").iterdir())) == 3, output


def check_models(tmp, env):
    """Only a Feature without a pull request needs a plan, and Opus."""
    code, output, calls, _ = check_run(
        tmp / "models", env, ["91", "92", "5"], prepare=lambda *_: {
            "20": pr_data("dev/92-x/main"),
            "21": pr_data("dev/91-x/8-y", base="dev/91-x/main")})
    assert code == 0, output
    models = {c["number"]: c["args"][c["args"].index("--model") + 1] for c in calls}
    assert models == {"91": "opus", "92": "sonnet", "5": "sonnet"}, models


def check_bugs(tmp, env):
    """The Bugs share one session, after all the other work."""
    def numbers(name, entries, pulls, **extra):
        code, output, calls, _ = check_run(
            tmp / name, {**env, **extra}, entries, prepare=lambda *_: pulls)
        assert code == 0, output
        return [c["number"] for c in calls]

    # 99 has its own pull request. 97 is in a Feature, 96 gets only a reply.
    own = {"20": pr_data("99-x")}
    entries = ["bugs", "93", "94", "95", "96", "97", "98", "99", "5"]
    assert numbers("bugs", entries, own) == ["96", "97", "98", "99", "5", "bugs"]

    # While a batch is in review, a new Bug waits. An answer does not.
    batch = {"20": pr_data("bugs/2026-01-01")}
    assert numbers("bugs-review", ["93"], batch) == []
    assert numbers("bugs-answer", ["95"], batch) == ["bugs"]

    # The end of a batch starts the next one, if a Bug waits.
    def bugs(status, parent=None, pulls=()):
        bug = {"number": 1, "status": {"name": status}, "parent": parent,
               "closedByPullRequestsReferences": {"nodes": list(pulls)}}
        return json.dumps({"data": {"repository": {"issues": {"nodes": [bug]}}}})

    for state, entry in [("OPEN", "merge-20"), ("MERGED", "remove-20"),
                         ("CLOSED", "remove-20")]:
        for n, (found, expected) in enumerate([
                (bugs("Todo"), ["bugs"]), (bugs("In progress"), ["bugs"]),
                (bugs("In review"), []), (bugs("Todo", parent={"number": 2}), []),
                (bugs("Todo", pulls=[{"number": 3}]), [])]):
            pulls = {"20": pr_data("bugs/2026-01-01", state=state)}
            got = numbers(f"bugs-{state}-{n}", [entry], pulls, BUGS=found)
            assert got == expected, (state, n, got)


def check_next(tmp, env):
    """The script of /do that puts a Feature back in the queue."""
    script = HERE.parents[1] / ".claude/skills/do/next.sh"
    queue = tmp / "next"
    queue.mkdir()
    env = {**env, "USDEED_HOOK_QUEUE": str(queue)}
    for background, number, code, entries in [
            ("", "4", 0, []), ("1", "../4", 2, []), ("1", "4", 0, ["4"]),
            ("1", "bugs", 0, ["4", "bugs"])]:
        result = subprocess.run([script, number], capture_output=True, text=True,
                                env={**env, "USDEED_BACKGROUND": background})
        assert result.returncode == code, result
        assert sorted(p.name for p in queue.iterdir()) == entries, result


def check_finish(tmp, env):
    """The script of /do that pushes. git and gh are fakes: the worktree has a
    fixed path, and nothing goes to GitHub."""
    script = HERE.parents[1] / ".claude/skills/do/finish.sh"
    tools = tmp / "finish"
    tools.mkdir()
    calls = tools / "calls"
    for name in ("git", "gh"):
        (tools / name).write_text(
            f'#!/bin/sh\necho "{name} $*" >>"{calls}"\n'
            'case "$*" in "pr list"*) echo 7 ;; esac\n')
        (tools / name).chmod(0o755)
    image = "/tmp/usdeed-screenshots/4/before.png"
    text = (f"body\n<!-- claude:end 1 -->\n![Before]({image})\n"
            "![other](/etc/passwd)\n![up](/tmp/usdeed-screenshots/4/../x.png)\n")
    result = subprocess.run(
        [script, "9-x", "fix: x", "9"], input=text, capture_output=True, text=True,
        env={**env, "PATH": f"{tools}{os.pathsep}{env['PATH']}"})
    assert result.returncode == 0, result
    log = calls.read_text()
    # Through the hook.
    assert "push origin 9-x" in log and "--no-verify" not in log, log
    assert f"gh pr comment 7 --attach={image} --body-file -\n" in log, log


def check_history(tmp, env):
    """The scripts of /do that write the local commits again before a push."""
    skill = HERE.parents[1] / ".claude/skills/do"
    origin, tree = tmp / "history.git", tmp / "history"
    git("init", "-q", "--bare", "-b", "main", str(origin))
    git("clone", "-q", str(origin), str(tree))

    def commit(name, text, message):
        (tree / name).write_text(text)
        git("-C", str(tree), "add", "-A")
        git("-C", str(tree), "commit", "-qm", message)
        return git("-C", str(tree), "rev-parse", "HEAD")

    def run(script, *args):
        result = subprocess.run([skill / script, *args, tree], env=env,
                                capture_output=True, text=True)
        return result.returncode, result.stdout.strip(), result.stderr

    start = commit("a", "1", "start")
    git("-C", str(tree), "push", "-q", "origin", "main")
    git("-C", str(tree), "checkout", "-qb", "9-x")

    # Nothing of the branch is on GitHub: only main is the floor.
    commit("b", "1", "wip")
    commit("c", "1", "wip again")
    assert run("floor.sh")[1] == start
    assert run("reorganize.sh", "start")[0] == 0
    assert "c" in git("-C", str(tree), "diff", "--name-only").split()
    assert run("reorganize.sh", "check")[0] == 1, "not committed"
    commit("d", "1", "feat: b and c\n\nIssue: #9")
    code, _, error = run("reorganize.sh", "check")
    assert code == 1 and "not the code that was reviewed" in error, error
    (tree / "d").unlink()
    git("-C", str(tree), "commit", "-qa", "--amend", "-m", "feat: b and c")
    code, _, error = run("reorganize.sh", "check")
    assert code == 1 and 'no "Issue: #<number>" line' in error, error
    git("-C", str(tree), "commit", "-q", "--amend", "-m", "feat: b and c\n\nIssue: #9")
    code, output, error = run("reorganize.sh", "check")
    assert code == 0 and output == "ok", error

    # With code, it builds one time: HEAD, and not the commits before it.
    tools, builds = tmp / "history-tools", tmp / "history-builds"
    tools.mkdir()
    cmake = tools / "cmake"
    cmake.write_text(f'#!/bin/sh\ngit -C "{tree}" rev-parse HEAD >>"{builds}"\n'
                     f'! [ -e "{tree}/broken.cpp" ]\n')
    cmake.chmod(0o755)
    env = {**env, "PATH": f"{tools}{os.pathsep}{env['PATH']}"}
    before = git("-C", str(tree), "rev-parse", "HEAD")
    commit("broken.cpp", "1", "feat: x\n\nIssue: #9")
    git("-C", str(tree), "update-ref", "refs/worktree/reviewed", "HEAD")
    code, _, error = run("reorganize.sh", "check")
    assert code == 1 and "does not build" in error, error
    builds.unlink()
    git("-C", str(tree), "mv", "broken.cpp", "x.cpp")
    git("-C", str(tree), "commit", "-qm", "feat: y\n\nIssue: #9")
    head = git("-C", str(tree), "rev-parse", "HEAD")
    git("-C", str(tree), "update-ref", "refs/worktree/reviewed", "HEAD")
    code, output, error = run("reorganize.sh", "check")
    assert code == 0 and output == "ok", error
    assert builds.read_text().split() == [head]
    git("-C", str(tree), "reset", "-q", "--hard", before)

    # After the push, the commits on GitHub are below the floor.
    git("-C", str(tree), "push", "-q", "origin", "9-x")
    pushed = git("-C", str(tree), "rev-parse", "HEAD")
    commit("e", "1", "wip")
    assert run("floor.sh")[1] == pushed
    run("reorganize.sh", "start")
    assert git("-C", str(tree), "rev-parse", "HEAD") == pushed
    git("-C", str(tree), "reset", "-q", "--hard", "refs/worktree/reviewed")

    # So is the merge of main on top of them.
    git("-C", str(tree), "checkout", "-q", "main")
    commit("f", "1", "on main")
    git("-C", str(tree), "push", "-q", "origin", "main")
    git("-C", str(tree), "checkout", "-q", "9-x")
    git("-C", str(tree), "reset", "-q", "--hard", pushed)
    git("-C", str(tree), "merge", "-q", "--no-edit", "origin/main")
    merge = git("-C", str(tree), "rev-parse", "HEAD")
    commit("g", "1", "wip")
    assert run("floor.sh")[1] == merge

    # A local branch that lost a commit of GitHub is an error.
    git("-C", str(tree), "reset", "-q", "--hard", start)
    code, _, error = run("floor.sh")
    assert code == 1 and pushed in error, error


def check_new_event(tmp, env):
    code, output, calls, _ = check_run(tmp / "again", env, ["3"])
    assert code == 0 and [c["number"] for c in calls] == ["3", "3"], output


def check_parallel(tmp, env):
    """Merges and replies do not wait for a session, unless it has their branch."""
    def run(name, hold, add, until, pulls=None, **extra):
        code, output, calls, _ = check_run(
            tmp / name, {**env, **extra, "HOLD": hold, "ADD": add, "UNTIL": until},
            [hold], prepare=lambda *_: pulls or {})
        assert code == 0, output
        waiting = (tmp / name / "calls.waiting").read_text().split()
        return waiting, [c["number"] for c in calls], output

    # 2 is the pull request of the running session, 1 is another one.
    pulls = {"1": pr_data("12-x"), "2": pr_data("40-x")}
    waiting, sessions, output = run(
        "beside", "40", "merge-1 merge-2 reply-41 reply-40 reply-43 44",
        "merge-1 reply-41", pulls)
    assert waiting == ["44", "merge-2", "reply-40", "reply-43"], (waiting, output)
    assert sessions[:2] == ["40", "41"], output
    assert sorted(sessions[2:]) == ["40", "43", "44"], output
    assert merged_numbers(tmp / "beside") == ["1", "2"], output

    # The pull request of a Task of the Feature 40 waits for its session.
    pulls = {"1": pr_data("12-x"),
             "2": pr_data("dev/40-x/43-y", base="dev/40-x/main")}
    waiting, _, output = run("task", "40", "merge-2 merge-1", "merge-1", pulls)
    assert waiting == ["merge-2"], (waiting, output)

    # "bugs" does not pass an issue that waits for its branch.
    _, sessions, output = run("last", "reply-48", "48 bugs", "")
    assert sessions == ["48", "48", "bugs"], output

    # A reply on a Bug starts the batch at once, also without a pull request.
    waiting, sessions, output = run("answer", "49", "reply-93", "reply-93 reply-bugs")
    assert not waiting and sessions == ["49", "bugs"], (waiting, output)

    # One reply at a time, beside the batch of Bugs or another session.
    waiting, sessions, output = run("replies", "45", "reply-46 reply-bugs", "reply-46")
    assert sessions[:2] == ["45", "46"] and sessions[2] == "bugs", output
    waiting, sessions, output = run("batch", "bugs", "reply-bugs reply-47", "reply-47")
    assert waiting == ["reply-bugs"] and sessions == ["bugs", "47", "bugs"], output


def check_refusals(tmp, env):
    for name, message, options in [
        ("human", "not of charlesfleche-bot", {"token": "token-of-charlesfleche"}),
        ("unset", "GH_TOKEN is not set", {"token": ""}),
        ("diverged", "fast-forward", {"diverged": True}),
    ]:
        code, output, calls, _ = check_run(tmp / name, env, ["5"], **options)
        assert code != 0 and message in output and not calls, (name, output)


def pr_data(branch, base="main", state="OPEN", head="", body="", title="fix: x",
            **extra):
    review = {"id": 1, "user": {"login": "charlesfleche"}, "state": "APPROVED",
              "body": body, "commit_id": "a" * 40}
    return {"state": state, "isDraft": False, "isCrossRepository": False,
            "baseRefName": base, "headRefName": branch, "headRefOid": head, "title": title,
            "closingIssuesReferences": [], "reviews": [review], **extra}


def gh_calls(tmp, command):
    lines = (tmp / "pulls.calls").read_text().splitlines()
    return {c[2]: c for c in map(json.loads, lines) if c[:2] == ["pr", command]}


def check_titles():
    for title in ["fix: x", "feat(do): x", "feat!: x", "refactor(core)!: x (#1)"]:
        assert semantic(title), title
    for title in ["", "Add x", "fix:x", "fix: ", "fix : x", "Fix: x", "feature: x",
                  "fix(): x", "fix(a: x", "fix(a)b: x", "fix(a)(b): x", "fix!(a): x"]:
        assert not semantic(title), title


def check_merges(tmp, env):
    task = "dev/6-x/8-y"

    def prepare(tmp, clone):
        git("-C", str(clone), "worktree", "add", "-qb", task, str(tmp / "tree"))
        head = git("-C", str(tmp / "tree"), "rev-parse", "HEAD")
        blocked = pr_data("16-x")
        blocked["reviews"].append(
            {**blocked["reviews"][0], "id": 2, "state": "CHANGES_REQUESTED"})
        return {
            # Only the title of a pull request to main counts.
            "1": pr_data(task, base="dev/6-x/main", head=head, body="and more",
                         title="Add x"),
            "2": pr_data("12-x"),
            "3": pr_data("13-x", body="one thing"),
            "4": pr_data("14-x", comments=[{"id": 9}]),
            "5": pr_data("15-x", fail=True),
            "6": blocked,
            "7": pr_data("17-x", state="MERGED"),
            "9": pr_data("19-x", isDraft=True),
            "10": pr_data("20-x", isCrossRepository=True),
            "11": pr_data("21-x", base="other"),
            "12": pr_data("22-x", title="Add x"),
        }

    numbers = ["1", "2", "3", "4", "5", "6", "7", "9", "10", "11", "12"]
    code, output, calls, _ = check_run(
        tmp / "merge", env, [f"merge-{n}" for n in numbers], prepare=prepare)
    assert code == 0, output
    merges = gh_calls(tmp / "merge", "merge")
    assert set(merges) == {"1", "2", "3", "4", "5"}, output
    for number, call in merges.items():
        assert call[3:-1] == [
            "--repo", REPO,
            *(["--merge"] if number == "1"
              else ["--squash", "--subject", f"fix: x (#{number})"]),
            "--match-head-commit", "a" * 40], call
    comments = gh_calls(tmp / "merge", "comment")
    assert set(comments) == {"5", "12"}, output
    assert comments["12"][-1].startswith("<!-- claude:error -->"), comments
    assert "The merge of this approved pull request failed" in comments["12"][-1], comments
    assert "not a semantic commit title" in comments["12"][-1], comments
    assert comments["5"][-1].startswith("<!-- claude:error -->"), comments
    assert "not mergeable" in comments["5"][-1], comments
    # The Feature of the Task, then the comments to main, then the failure.
    assert sorted(c["number"] for c in calls) == ["13", "14", "15", "22", "6"], output
    assert not (tmp / "merge" / "tree").exists(), output


def task_pr(*commits, state="OPEN", waits=None, author="charlesfleche-bot",
            on=None):
    """A pull request of a Task, approved at its last commit. Its base is the
    Feature branch, or with "on" the branch of the Task with this last commit."""
    base = f"dev/6-x/8-{on}" if on else "dev/6-x/main"
    pr = pr_data(f"dev/6-x/8-{commits[-1]}", base=base, state=state,
                 head=commits[-1], commits=list(commits))
    pr["reviews"][0]["commit_id"] = commits[-1]
    if waits:
        pr["thread"] = [{"author": {"login": author},
                         "body": f"<!-- claude:waiting {waits} -->\nNot merged"}]
    return pr


def merged_numbers(tmp):
    lines = (tmp / "pulls.calls").read_text().splitlines()
    return [c[2] for c in map(json.loads, lines) if c[:2] == ["pr", "merge"]]


def check_dependencies(tmp, env):
    def pulls(tmp, clone):
        # 21 started from 20 at "a1". 20 got "a2" later. 19 is from a fork.
        fork = task_pr("a1")
        fork["isCrossRepository"] = True
        return {"19": fork, "20": task_pr("a1", "a2"), "21": task_pr("a1", "b1"),
                "22": task_pr("c1"), "23": task_pr("d1")}

    code, output, calls, _ = check_run(
        tmp / "wait", env, ["merge-21"], prepare=pulls)
    assert code == 0 and not calls and not merged_numbers(tmp / "wait"), output
    comment = gh_calls(tmp / "wait", "comment")["21"][-1]
    assert comment.startswith("<!-- claude:waiting 20 -->"), comment
    assert "Approve #20 first" in comment, comment

    # The dependent first: it merges after 20, before the session of the Feature.
    code, output, calls, _ = check_run(
        tmp / "order", env, ["merge-21", "merge-20"], prepare=pulls)
    assert code == 0 and merged_numbers(tmp / "order") == ["20", "21"], output
    assert [(c["number"], c["merged"]) for c in calls] == [("6", ["20", "21"])], output

    code, output, _, _ = check_run(
        tmp / "independent", env, ["merge-23", "merge-22"], prepare=pulls)
    assert code == 0 and merged_numbers(tmp / "independent") == ["23", "22"], output
    assert not gh_calls(tmp / "independent", "comment"), output

    # By hand: enqueue.py queues "remove-20" and "6", a session can be older.
    code, output, calls, _ = check_run(
        tmp / "hand", env, ["5", "remove-20", "6"], prepare=lambda *_: {
            "20": task_pr("a1", state="MERGED"),
            "21": task_pr("a1", "b1", waits=20)})
    assert code == 0 and merged_numbers(tmp / "hand") == ["21"], output
    assert [(c["number"], c["merged"]) for c in calls] == [
        ("5", ["20", "21"]), ("6", ["20", "21"])], output

    def stale(tmp, clone):
        pushed = task_pr("a1", "b1", waits=20)
        pushed["headRefOid"] = "b2"
        return {"20": task_pr("a1", state="MERGED"), "21": pushed,
                "22": task_pr("c1", waits=20, author="stranger"),
                "23": task_pr("d1", state="CLOSED"),
                "24": task_pr("d1", "e1", waits=23)}

    code, output, _, _ = check_run(
        tmp / "stale", env, ["remove-20", "remove-23"], prepare=stale)
    assert code == 0 and not merged_numbers(tmp / "stale"), output

    # 21 started from 20, and 20 is rejected. 24 waited for 23, then 23 too.
    def rejected(tmp, clone):
        return {"20": task_pr("a1", state="CLOSED"), "21": task_pr("a1", "b1"),
                "23": task_pr("d1", state="CLOSED"),
                "24": task_pr("d1", "e1", waits=23)}

    code, output, _, _ = check_run(
        tmp / "rejected", env, ["merge-21", "remove-23"], prepare=rejected)
    assert code == 0 and not merged_numbers(tmp / "rejected"), output
    comments = gh_calls(tmp / "rejected", "comment")
    for number, other in [("21", "20"), ("24", "23")]:
        comment = comments[number][-1]
        assert comment.startswith(f"<!-- claude:waiting {other} -->"), comment
        assert f"reopen #{other}" in comment, comment

    # A branch with a closed pull request and a new one. 25 is replaced by 30,
    # and 26 started from it. 27 is replaced by 29, and 28 started from it.
    def replaced(tmp, clone):
        def again(pr):
            return {**pr, "state": "CLOSED"}

        first, second = task_pr("a1"), task_pr("c1")
        return {"25": again(first), "26": task_pr("a1", "b1"), "27": again(second),
                "28": task_pr("c1", "d1"), "29": second, "30": first}

    code, output, _, _ = check_run(
        tmp / "replaced", env, ["merge-26"], prepare=replaced)
    assert code == 0 and not merged_numbers(tmp / "replaced"), output
    comment = gh_calls(tmp / "replaced", "comment")["26"][-1]
    assert "Approve #30 first" in comment, comment
    # Neither its own closed pull request, nor the dependent 28, blocks 29.
    code, output, _, _ = check_run(
        tmp / "same", env, ["merge-29", "merge-30"], prepare=replaced)
    assert code == 0 and merged_numbers(tmp / "same") == ["29", "30"], output


def edits(tmp):
    """The new base of each pull request that got one."""
    file = tmp / "pulls.calls"
    calls = map(json.loads, file.read_text().splitlines())
    return {c[2]: c[c.index("--base") + 1] for c in calls if c[:2] == ["pr", "edit"]}


def check_stacks(tmp, env):
    feature = "dev/6-x/main"

    # 21 is stacked on 20. 23 started from 20 too, with the Feature as base.
    def pulls(tmp, clone):
        return {"20": task_pr("a1"), "21": task_pr("a1", "b1", on="a1"),
                "23": task_pr("a1", "e1")}

    code, output, calls, _ = check_run(
        tmp / "stack", env, ["merge-21", "merge-23"], prepare=pulls)
    assert code == 0 and not calls and not merged_numbers(tmp / "stack"), output
    assert not edits(tmp / "stack"), output
    comments = gh_calls(tmp / "stack", "comment")
    for number in ["21", "23"]:
        assert comments[number][-1].startswith("<!-- claude:waiting 20 -->"), comments
        assert "Approve #20 first" in comments[number][-1], comments

    # After the merge of 20, both merge into the Feature branch.
    code, output, calls, _ = check_run(
        tmp / "stack-order", env, ["merge-21", "merge-23", "merge-20"],
        prepare=pulls)
    assert code == 0, output
    merged = merged_numbers(tmp / "stack-order")
    assert merged[0] == "20" and sorted(merged[1:]) == ["21", "23"], output
    assert edits(tmp / "stack-order") == {"21": feature}, output
    assert [c["number"] for c in calls] == ["6"], output

    # By hand. 22 has no approval: it only gets the new base.
    code, output, _, _ = check_run(
        tmp / "stack-hand", env, ["remove-20"], prepare=lambda *_: {
            "20": task_pr("a1", state="MERGED"),
            "21": task_pr("a1", "b1", on="a1", waits=20),
            "22": task_pr("a1", "c1", on="a1")})
    assert code == 0 and merged_numbers(tmp / "stack-hand") == ["21"], output
    assert edits(tmp / "stack-hand") == {"21": feature, "22": feature}, output

    # The approval runs, and the base did not change yet.
    code, output, _, _ = check_run(
        tmp / "stack-late", env, ["merge-21"], prepare=lambda *_: {
            "20": task_pr("a1", state="MERGED"),
            "21": task_pr("a1", "b1", on="a1")})
    assert code == 0 and merged_numbers(tmp / "stack-late") == ["21"], output
    assert edits(tmp / "stack-late") == {"21": feature}, output

    # Without a merge of 20, the base stays.
    code, output, _, _ = check_run(
        tmp / "stack-rejected", env, ["remove-20"], prepare=lambda *_: {
            "20": task_pr("a1", state="CLOSED"),
            "21": task_pr("a1", "b1", on="a1", waits=20)})
    assert code == 0 and not merged_numbers(tmp / "stack-rejected"), output
    assert not edits(tmp / "stack-rejected"), output
    assert "reopen #20" in gh_calls(tmp / "stack-rejected", "comment")["21"][-1]

    # The base is a Task branch of another Feature, also with a merged one.
    def foreign(tmp, clone):
        other = pr_data("dev/7-x/8-z", base="dev/7-x/main", state="MERGED",
                        head="f1")
        pr = task_pr("g1")
        pr["baseRefName"] = other["headRefName"]
        return {"20": other, "21": pr}

    code, output, _, _ = check_run(
        tmp / "stack-foreign", env, ["merge-21"], prepare=foreign)
    assert code == 0 and not merged_numbers(tmp / "stack-foreign"), output
    assert not edits(tmp / "stack-foreign"), output


def check_open_tasks(tmp, env):
    def task(feature, number, state="MERGED", fork=False):
        pr = pr_data(f"dev/{feature}-x/{number}-y", base=f"dev/{feature}-x/main",
                     state=state)
        pr["isCrossRepository"] = fork
        return pr

    def feature(number, tasks=None):
        return pr_data(f"dev/{number}-x/main", **({} if tasks is None else {"tasks": tasks}))

    def pulls(tmp, clone):
        return {
            # 8 has no pull request of ours, 9 has an open one after a closed one.
            "30": feature(6, [(8, "OPEN", "Task"), (9, "OPEN", "Bug"),
                              (10, "OPEN", "Task"), (11, "OPEN", "Task"),
                              (12, "CLOSED", "Task"), (13, "OPEN", "Feature")]),
            "31": task(6, 8, fork=True),
            "32": task(6, 9, state="CLOSED"),
            "33": task(6, 9, state="OPEN"),
            "34": task(6, 10),
            "35": task(6, 11, state="CLOSED"),
            # Merged, rejected, and closed Tasks do not block.
            "40": feature(7, [(14, "OPEN", "Task"), (15, "OPEN", "Bug"),
                              (16, "CLOSED", "Task")]),
            "41": task(7, 14),
            "42": task(7, 15, state="CLOSED"),
            "50": feature(5),  # The lookup fails.
            # Its pull request closes its Tasks, but 21 was added later.
            "80": {**feature(2, [(20, "OPEN", "Task")]),
                   "closingIssuesReferences": [{"number": 2}, {"number": 20}]},
            "81": {**feature(1, [(20, "OPEN", "Task"), (21, "OPEN", "Task")]),
                   "closingIssuesReferences": [{"number": 1}, {"number": 20}]},
            # Stacked: 17 is rejected. 19 is merged, but only into the branch of
            # 18, which is rejected too.
            "60": feature(4, [(17, "OPEN", "Task")]),
            "61": {**task(4, 17, state="CLOSED"), "baseRefName": "dev/4-x/16-y"},
            "70": feature(3, [(19, "OPEN", "Task")]),
            "71": {**task(3, 19), "baseRefName": "dev/3-x/18-y",
                   "headRefOid": "h1"},
        }

    code, output, calls, _ = check_run(
        tmp / "tasks", env, ["merge-30", "merge-40", "merge-60", "merge-70", "merge-80",
                              "merge-81"], prepare=pulls)
    assert code == 0 and merged_numbers(tmp / "tasks") == ["40", "60", "80"], output
    comments = gh_calls(tmp / "tasks", "comment")
    assert set(comments) == {"30", "70", "81"}, output
    assert "does not close: #19." in comments["70"][-1], comments
    assert "does not close: #21." in comments["81"][-1], comments
    comment = comments["30"][-1]
    assert comment.startswith("<!-- claude:waiting 8 -->"), comment
    assert "does not close: #8, #9." in comment, comment
    # The merge of 60 has no comments, so no session.
    assert not calls, output

    code, output, _, _ = check_run(
        tmp / "lookup", env, ["merge-50"], prepare=pulls)
    assert code != 0 and "failed: merge-50" in output, output
    assert not merged_numbers(tmp / "lookup"), output


def check_worktrees(tmp, env):
    names = ["clean", "untracked", "modified", "ahead", "open"]

    def prepare(tmp, clone):
        git("-C", str(clone), "config", "status.showUntrackedFiles", "no")
        head = git("-C", str(clone), "rev-parse", "HEAD")
        for name in names:
            git("-C", str(clone), "worktree", "add", "-qb", name, str(tmp / name))
        (tmp / "clean" / "build").mkdir()
        (tmp / "clean" / "build" / "object.o").touch()
        (tmp / "untracked" / "new").touch()
        (tmp / "modified" / ".gitignore").write_text("changed")
        git("-C", str(tmp / "ahead"), "commit", "-qm", "local", "--allow-empty")
        # "main" is checked out in the main working tree, "gone" nowhere.
        pulls = {str(n): pr_data(name, state="CLOSED", head=head)
                 for n, name in enumerate([*names, "main", "gone"])}
        pulls["4"]["state"] = "OPEN"
        return pulls

    code, output, calls, _ = check_run(
        tmp / "trees", env, [f"remove-{n}" for n in range(7)], prepare=prepare)
    assert code == 0 and not calls, output
    kept = {name for name in names if (tmp / "trees" / name).exists()}
    assert kept == {"untracked", "modified", "ahead", "open"}, output
    assert (tmp / "trees" / "clone" / ".gitignore").exists(), output


def main():
    check_titles()
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / "bin").mkdir()
        for name, text in [("gh", FAKE_GH), ("claude", FAKE_CLAUDE),
                           ("systemctl", FAKE_SYSTEMCTL)]:
            (tmp / "bin" / name).write_text(text)
            (tmp / "bin" / name).chmod(0o755)
        # The short PATH of systemd. HOME hides the real claude and git config.
        env = {"PATH": f"{tmp}/bin:/usr/bin:/bin", "HOME": str(tmp),
               "GIT_CONFIG_NOSYSTEM": "1", "LANG": "C"}
        with ThreadPoolExecutor() as pool:
            checks = [check_hook, check_lost_event, check_sessions, check_models,
                      check_bugs, check_finish, check_history,
                      check_next, check_new_event,
                      check_parallel,
                      check_refusals, check_merges, check_dependencies,
                      check_stacks, check_open_tasks, check_worktrees]
            for future in [pool.submit(check, tmp, env) for check in checks]:
                future.result()
    print("ok")


if __name__ == "__main__":
    main()
