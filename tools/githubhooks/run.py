#!/usr/bin/env python3
"""Start a Claude session for each issue of the queue folder, one at a time."""

import os
import shutil
import subprocess
import sys
import time
import uuid
from pathlib import Path

BOT = "charlesfleche-bot"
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
        number = entry.name
        if not (number.isascii() and number.isdigit()
                and entry.is_file() and not entry.is_symlink()):
            # Anything left here starts the service again for ever. Do not
            # delete it: the path of the queue can be wrong.
            rejected = Path(f"{queue}.rejected")
            rejected.mkdir(exist_ok=True)
            shutil.move(entry, rejected / f"{number}.{time.time_ns()}")
            print(f"moved a strange entry to {rejected}", flush=True)
            continue
        # Remove first: a session that fails must not loop.
        entry.unlink()
        try:
            session(number, clone)
        except (OSError, RuntimeError, subprocess.SubprocessError) as error:
            print(f"#{number}: failed: {error}", file=sys.stderr, flush=True)
            failed.append(number)

    if failed:
        # The alert has the last lines of the journal: end with what to do.
        files = " ".join(str(queue / n) for n in failed)
        sys.exit(f"failed: {' '.join(failed)}. To try again: touch {files}")


if __name__ == "__main__":
    main()
