# GitHub hooks

The actions of the maintainer on GitHub start `/do <issue>` sessions on `ws`. An approval merges the pull request. The plan is in `docs/plans/PLAN-0003-github_hooks.md`.

```
GitHub -> webhook (hooks.json) -> enqueue.py -> queue folder -> run.py -> claude, or gh
```

- `hooks.json`: rules for the Debian `webhook` package. They check the signature, the sender, the event, and the action.
- `enqueue.py`: changes an event into empty files in the queue folder. The name of a file gives the work (see "Queue").
- `run.py`: takes the queue files: `remove-` files first, then `merge-` files, then the oldest first (see "What runs at the same time").
- `check.py`: tests all of this.

The `status_changed` payload of GitHub is in public preview, so it can change. `enqueue.py` reads `status.id` (3 is "Todo"). If the field is missing, the delivery fails with an error that says so.

## Queue

| File | What `run.py` does |
|---|---|
| `<issue>` | It starts `/do <issue>`, with Opus for a Feature that needs a plan, else with Sonnet. |
| `bugs` | It starts `/do bugs`, with Sonnet, when the queue has nothing else (see "Bugs"). |
| `reply-<issue>`, `reply-bugs` | For a comment or a review: it starts the same session as `<issue>` or `bugs`, but beside the other sessions. |
| `merge-<pr>` | It merges the approved pull request with `gh`, without a Claude session. |
| `remove-<pr>` | It removes the worktree of the closed pull request from the session clone. For a pull request of a Task, it also queues the approvals that waited for it. After a merge, it first changes the base of the pull requests that are stacked on it (see "Stacked pull requests"). |

A session of a Feature does one Task. If there is more to do, it puts the Feature back at the end of the queue (`.claude/skills/do/next.sh`), so the other issues are not blocked. The sessions of the Bugs do the same with `bugs`.

## What runs at the same time

- At most two sessions: one for `<issue>` or `bugs`, and one for `reply-`.
- `merge-` and `remove-` do not wait for a session.
- A comment or a review on a Bug of the batch queues `reply-bugs`, also before the batch has a pull request.
- Work that uses the branch of a running session waits until the session ends. A session of a Task or a Bug with a parent Feature uses the branch of the Feature.
- The clone is updated only when no session runs.

## Bugs

Set the status of each Bug to "Todo" on its own. The Bugs share one pull request, from a branch `bugs/<date>`:

- `run.py` starts no session for such a Bug. It puts `bugs` in the queue instead. This entry always comes last, so the Bugs wait until there is no other work.
- `/do bugs` takes all the Bugs that are "Todo". A Bug that you set to "Todo" before the pull request is opened joins it.
- One pull request at a time: while it is open, a new "Todo" Bug waits. The merge or the close of the pull request starts the next batch.

Not in the batch: a Bug of a Feature, which is done with the Feature, and a Bug that has its own open pull request.

## Reviews

| Review of `charlesfleche` | Result |
|---|---|
| Approve | The hook merges the pull request: with a merge commit into a Feature branch, with a squash into `main`. It never merges into the branch of a Task. |
| Request changes | `/do` works on the pull request again. |
| Comment | `/do` replies or works. |

`run.py` merges only the approved commit. It does not merge a draft, a pull request of a fork, or a pull request with another base: not `main`, not a Feature branch, and not the branch of a Task of the same Feature. It does not merge if a later review requests changes.

- A Task can start from a Task that is not merged yet. If the approved commit has commits of an older Task of the same Feature whose pull request is not merged, `run.py` does not merge. A comment says which pull request to approve first. After that merge, also by hand, the waiting approval merges, if the pull request got no new commit.
- The same is true after you reject the older Task: the other pull request does not merge while it has these commits. `/do <feature>` removes these commits with a rebase, and the pull request then needs a new approval. To keep the commits, reopen the rejected pull request and approve it. A closed pull request that a new one from the same branch replaces does not count.
- The pull request of a Feature closes the Feature and its Tasks (`Closes #<number>`). It does not merge into `main` while the Feature has an open Task or Bug that it does not close, for example one that you added later. A Task whose own pull request is merged or closed does not count. A comment names the open ones. Do them, or close their issues, then approve again.
- After the merge into a Feature branch, `/do <feature>` starts. An approval with comments also merges: `/do` reads them as input.
- After the merge into `main`, `/do <issue>` starts only if the approval has a text or inline comments.
- A pull request to `main` needs a semantic title: `<type>(<scope>)!: <description>`. The scope and the `!` are optional. The types are `build`, `chore`, `ci`, `docs`, `feat`, `fix`, `perf`, `refactor`, `revert`, `style`, and `test`. The versions will come from the commit titles on `main`. With another title, the merge fails. `run.py` does not check the title of a pull request to a Feature branch, or the commits of a branch.
- If the merge fails, `run.py` writes the reason in a comment on the pull request, and `/do <issue>` starts.

To get changes before the merge, use "Request changes".

To reject a Task, close its pull request without a merge. `/do <feature>` starts.

`run.py` removes a worktree only if it has no change that is not committed, and if its `HEAD` is the last commit of the pull request. Else it keeps the worktree, and writes the reason in the log. It does this also after a merge or a close by hand. It does not delete branches.

## Stacked pull requests

The base of a Task pull request is the branch that the Task starts from: the Feature branch, or the branch of an earlier Task that is not merged yet. "Files changed" then shows only the changes of this Task.

- After the merge of the earlier Task, also by hand, `run.py` changes the base of the stacked pull request to the branch that got the merge, usually the Feature branch.
- After a close without a merge, the base stays. `/do <feature>` changes it when it removes the rejected code.
- An approval of a stacked pull request never merges into the branch of the other Task. If that Task is merged, `run.py` changes the base and merges. Else it does not merge, and the approval waits.

A merge by hand on GitHub goes into the base. Merge a stack by hand from the bottom, and merge a pull request only after its base is the Feature branch. Or approve it.

## Environment

| Variable | Used by | Value |
|---|---|---|
| `USDEED_HOOK_SECRET` | `webhook` | The secret of the GitHub webhook. If it is empty, each delivery fails. |
| `USDEED_HOOK_QUEUE` | `webhook`, `run.py` | Absolute path of the queue folder. Use it for nothing else. |
| `USDEED_HOOK_CLONE` | `webhook`, `run.py` | Absolute path of the clone of the sessions. |
| `GH_TOKEN` | `webhook`, `run.py` | A GitHub token. For `run.py`, it must be the token of `charlesfleche-bot`, with the right to merge. |

## Install

1. Install the packages `webhook`, `gh`, `git`, and `python3`. Install Claude Code, and log in.
2. Make a clone for the sessions only, on `main`. `git pull` must work there without a terminal: use an HTTPS URL, or an SSH key that needs no passphrase.
3. Add the systemd user units, from the `si` repository. They run only while the maintainer is logged in on `ws`. The units must do this:

| Unit | What it must do |
|---|---|
| `usdeed-webhook.service` | Set `USDEED_HOOK_CLONE`. In `<clone>/tools/githubhooks`, run `webhook -verbose -template -hooks hooks.json -ip 192.168.87.12 -port 9000`. Never use `-debug`: it logs the payloads. |
| `ntfy-failure@.service` | Send a notification. `hooks.json` and `usdeed-run.service` start it. |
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

## Protect `main`

The ruleset of `main` must require one approval, dismiss the approval after a new push, and permit only the squash merge. The bot must not be an administrator of the repository. The bot can then merge into `main` only what the maintainer approved.

Do not use the auto-merge of GitHub: it needs a rule on the Feature branches, and this rule would block the direct pushes of `/do`.

## Lost events

The hook accepts an event, but cannot put it in the queue: `enqueue.py` is missing, or it fails. GitHub gets an HTTP 500, and the event is lost. The hook then starts `ntfy-failure@usdeed-event-lost.service`. The notification is "usdeed-event-lost failed". It has no log: `usdeed-event-lost` is not a unit, only a name. Do not put a unit with logs there: the log of `webhook` can hold text of strangers, and the notification goes to ntfy.sh.

A request that is refused or ignored sends no notification.

To send the lost event again:

1. Find the cause: `journalctl --user -u usdeed-webhook`. Correct it.
2. On GitHub, open Settings, Webhooks, the webhook, Recent Deliveries. Open each failed delivery, and click Redeliver. Do this within 3 days. GitHub does not do it by itself.

After 3 days, add the entry to the queue by hand (see "Use").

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

Do an entry again, for example after a failure. A failed entry does not start again by itself.

```sh
touch <queue>/<issue>
touch <queue>/merge-<pr>
```

Send a delivery again: see "Lost events". The response of a delivery says what was queued, or why it was ignored.

`run.py` moves anything that is not an entry of the "Queue" table from the queue folder to `<queue>.rejected`.

## Check

```sh
tools/githubhooks/check.py
```

It needs `webhook`, `git`, and `python3`. It starts `webhook` on a free local port, with a fake `gh`, `claude`, and `systemctl`.
