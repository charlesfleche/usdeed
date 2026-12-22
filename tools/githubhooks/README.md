# GitHub hooks

The actions of the maintainer on GitHub start `/do <issue>` sessions on `ws`. The plan is in `docs/plans/PLAN-0003-github_hooks.md`.

```
GitHub -> webhook (hooks.json) -> enqueue.py -> queue folder -> run.py -> claude
```

- `hooks.json`: rules for the Debian `webhook` package. They check the signature, the sender, the event, and the action.
- `enqueue.py`: changes an event into an issue number, and makes an empty file with this name in the queue folder.
- `run.py`: takes the queue files, the oldest first, and starts one session at a time.
- `check.py`: tests all of this.

The `status_changed` payload of GitHub is in public preview, and was not seen with real data. `enqueue.py` reads `status.id` (4 is "In progress"). If the field is missing, the delivery fails with an error that says so.

## Environment

| Variable | Used by | Value |
|---|---|---|
| `USDEED_HOOK_SECRET` | `webhook` | The secret of the GitHub webhook. If it is empty, each delivery fails. |
| `USDEED_HOOK_QUEUE` | `webhook`, `run.py` | Absolute path of the queue folder. Use it for nothing else. |
| `USDEED_HOOK_CLONE` | `run.py` | Absolute path of the clone of the sessions. |
| `GH_TOKEN` | `webhook`, `run.py` | A GitHub token. For `run.py`, it must be the token of `charlesfleche-bot`. |

## Install

1. Install the packages `webhook`, `gh`, `git`, and `python3`. Install Claude Code, and log in.
2. Make a clone for the sessions only, on `main`. `git pull` must work there without a terminal: use an HTTPS URL, or an SSH key that needs no passphrase.
3. Add the systemd user units, from the `si` repository. They run only while the maintainer is logged in on `ws`. The units must do this:

| Unit | What it must do |
|---|---|
| `usdeed-webhook.service` | In `<clone>/tools/githubhooks`, run `webhook -verbose -template -hooks hooks.json -ip 192.168.87.12 -port 9000`. Never use `-debug`: it logs the payloads. |
| `usdeed-run.path` | Start `usdeed-run.service` with `DirectoryNotEmpty=<queue>`. |
| `usdeed-run.service` | Run `<clone>/tools/githubhooks/run.py` as `Type=oneshot`, with `OnFailure=ntfy-failure@%n.service`. |

The hook is at `/hooks/usdeed`. The proxy sends `https://githubhooks.charlesfleche.net/usdeed` there.

`run.py` stops a session after 6 hours, and continues with the next one. Do not set `TimeoutStartSec` in the unit: it would limit all the sessions of a run together.

Restart `usdeed-webhook.service` after a change of `hooks.json`.

## Create the webhook on GitHub

In the repository: Settings, Webhooks, Add webhook.

- Payload URL: `https://githubhooks.charlesfleche.net/usdeed`
- Content type: `application/json`
- Secret: the value of `USDEED_HOOK_SECRET`
- Events: Issues, Issue comments, Pull requests, Pull request reviews

## Use

Pause, for example before you comment on an issue that is open in a terminal. The events wait in the queue. A session that runs continues.

```sh
systemctl --user stop usdeed-run.path
systemctl --user start usdeed-run.path  # continue
```

Read the logs:

```sh
journalctl --user -u usdeed-webhook -u usdeed-run
```

Resume a session. The log of `usdeed-run` gives its id:

```sh
cd <clone>
claude --resume <session id>
```

Start a session again, for example after a failure. A failed session does not start again by itself.

```sh
touch <queue>/<issue>
```

Send a delivery again: on GitHub, Settings, Webhooks, the webhook, Recent Deliveries, Redeliver. GitHub does not send a failed delivery again by itself, and keeps it for 3 days. The response of a delivery says `queued #<issue>`, or why it was ignored.

`run.py` moves anything that is not an issue number from the queue folder to `<queue>.rejected`.

## Check

```sh
tools/githubhooks/check.py
```

It needs `webhook`, `git`, and `python3`. It starts `webhook` on a free local port, with a fake `gh` and a fake `claude`.
