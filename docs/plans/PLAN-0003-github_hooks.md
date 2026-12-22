# Plan: start `/do` from GitHub webhooks

Feature: #3

## Goal

The actions of the maintainer on GitHub start Claude sessions on the workstation `ws`, without a terminal. An approval merges the pull request.

```
GitHub -> Caddy on pi (https://githubhooks.charlesfleche.net/usdeed)
       -> webhook on ws (192.168.87.12:9000)
       -> queue folder (one file for each piece of work)
       -> claude -p "/do <issue>", or gh
```

## What the events do

| Event | GitHub event and action | Result |
|---|---|---|
| A Feature, Task or Bug moves to "Todo" | `issues`, `status_changed` | `/do <issue>` |
| A comment on an issue | `issue_comment`, `created` | `/do <issue>` |
| A comment on a pull request | `issue_comment`, `created` (the payload has `issue.pull_request`) | `/do <issue of the pull request>` |
| A review that requests changes or comments | `pull_request_review`, `submitted` | `/do <issue of the pull request>` |
| An approval | `pull_request_review`, `submitted`, with `state` `approved` | Merge the pull request (see "An approval merges") |
| A merged Task pull request | `pull_request`, `closed`, with `merged` true | `/do <Feature>`, and remove the worktree |
| Another closed pull request | `pull_request`, `closed` | Remove the worktree |

Rules for all the events:

- Only the sender `charlesfleche` counts. The repository is public, and `/do` itself sets statuses and posts comments as `charlesfleche-bot`: without this rule, strangers could start sessions and `/do` could start itself.
- A comment or a review whose body starts with `<!-- claude:` never counts. A Claude session without `GH_TOKEN` writes as `charlesfleche`, and must not start another session.
- The hook does not listen to `pull_request_review_comment`. A review with ten inline comments must start one session, not eleven.
- A new Bug starts nothing. Claude still creates issues for the bugs that it finds, and they stay in the backlog until the maintainer moves them to "Todo".
- "Todo" is what the maintainer wants next, and "In progress" is what a session does now. Only the maintainer sets "Todo". `/do` sets "In progress" when it picks the issue up.

The issue of a pull request comes from its branch name:

| Branch | Issue |
|---|---|
| `<number>-<name>` | `<number>` |
| `dev/<feature>-<name>/main` | `<feature>` |
| `dev/<feature>-<name>/<task>-<name>` | `<task>`. After a merge: `<feature>` |

An `issue_comment` payload does not have the branch name. Get it with `gh pr view`.

## Design decisions

### Receiver: the Debian `webhook` package

It checks the HMAC signature of GitHub, filters with JSON rules, and starts a command. `apt` keeps it up to date. The secret stays out of the repository: `webhook -template` reads it from the environment with `{{ getenv "NAME" | js }}`. This was tested on `ws` with version 2.8.0: a good signature gives 200, and a bad one gives 500.

Rejected:

- A Python server of our own, run with `uv`: more code to maintain.
- A self-hosted GitHub Actions runner: GitHub advises against it for a public repository.

### Every event becomes a file name

An accepted event writes an empty file in a queue folder. Its name is an issue number, `merge-<pr>`, or `remove-<pr>`. A systemd path unit (`DirectoryNotEmpty=`) starts a oneshot service that takes the files one at a time.

- Only a number goes from the public payload to Claude, and to the names of the files.
- Events for the same issue merge. This is safe, because `/do` reads all the new comments.
- The queue survives a restart.
- The run script removes the file before it does the work. An event that arrives during the session makes the file again, so it is not lost, and a session that fails does not loop.
- To pause, stop the path unit. The events wait in the queue. The maintainer does this before commenting on an issue that is open in a terminal session.

Sessions run one at a time for the whole repository. Parallel sessions can come later.

### An approval merges

The review is the only input of the maintainer on a pull request. `run.py` merges with `gh pr merge`, without a Claude session: the rule is fixed, so a model is not necessary. `/do` never merges. `tools/githubhooks/README.md` gives the rules.

- The merge is in the queue service, not in the webhook: GitHub waits only 10 seconds, and a timeout would leave an unknown result. The cost is that an approval waits for the running session.
- `run.py` reads the pull request and the reviews again before the merge, because the approval can be old. It passes the approved commit to `--match-head-commit`.
- The bot merges, so the hook drops the `closed` event. `run.py` queues the next work itself.
- Worktrees are removed in the queue service too, so that no session runs at the same time. `--force` is never used.
- Rejected: the auto-merge of GitHub. It waits only if a rule of the base branch requires an approval. This rule on the Feature branches would also block the direct pushes of `/do`.

### The session

- `claude -p "/do <issue>" --permission-mode auto`. The allowlist of `.claude/settings.json` applies, and a classifier judges the other commands. The allowlist alone stops the work at each unlisted command. Bypassing the permissions is not acceptable, because the sessions can read text from strangers.
- It starts in a separate clone, updated from `main` before each session. An experiment in the main clone then cannot break the background work.
- It refuses to run without `GH_TOKEN` of `charlesfleche-bot`.
- `run.py` stops it after 6 hours, so that it cannot block the queue. A systemd limit would count all the sessions of a run together.
- If it fails, `OnFailure=ntfy-failure@%n.service` alerts the maintainer. This unit exists on `ws`, and sends the last 20 lines of the journal through ntfy.sh. The journal must not hold a secret.

### What `/do` does in the background

- It ignores the text of anybody except `charlesfleche` and `charlesfleche-bot`.
- If the issue is not "Todo" or "In progress" and has no pull request, it only replies to the comment. It can read the code, but it does not make a branch or change code.
- If the new input on a pull request is only a question, it answers without the implementer.
- For a Feature without Tasks, it plans on GitHub: one comment on the issue for each round of questions. It creates the Tasks and the draft pull request after the maintainer approves the plan in a comment. Then it stops. The implementation needs a new trigger: a comment on the Feature or on its pull request, or a Task that moves to "Todo".
- Planning in a terminal does not change.

### Statuses that GitHub changes itself

GitHub moves an issue to "In progress" when a draft pull request is linked to it, and to "In review" when this pull request is ready. A `Closes` line makes the link. The `Closes` lines of a new Feature pull request thus moved all its Tasks to "In progress".

- The draft pull request of a Feature has a `Closes` line only for the Feature. It lists the Tasks without this keyword. `/do` closes a Task when its pull request is merged into the Feature branch.
- A Task then stays in the backlog until somebody starts it, and "In progress" keeps its meaning for the maintainer.
- These changes start nothing, because the hook listens only to "Todo".

### Split between the repositories

- `usdeed` has the hook rules, the scripts, the README, and the changes to `/do`.
- `si`, the Ansible repository of the home machines, has the package, the systemd units, the secrets, and the Caddy site. Its roles already own their systemd units. The changes go in a branch without a pull request, and the maintainer merges it.

### Availability

The services are user units, and run only while the maintainer is logged in on `ws`. A logout stops them, and the session that runs. Lingering is off: it would start all the user units of `ws` at boot. GitHub does not send failed deliveries again. The maintainer can send them again by hand on GitHub for 3 days.

## Tasks

1. **Prepare `/do` for background sessions.** Depends on nothing.
2. **Plan Features in the background.** Depends on 1.
3. **Add the hook rules and the scripts in `tools/githubhooks/`.** Depends on 1.
4. **Deploy from `si`, and test each trigger.** Depends on 2 and 3. The maintainer and Claude do it together in a terminal, not through the hook.

## Out of scope

- Parallel sessions.
- Automatic catch-up of the events missed while `ws` is off, or while nobody is logged in.
- Detection of open terminal sessions.
