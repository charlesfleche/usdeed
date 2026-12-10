---
name: do
description: Implement a GitHub Task or Bug issue of this repository with a team of agents (git, implementation, code review, security review), from the branch to the pull request.
argument-hint: <issue number>
disable-model-invocation: true
---

# /do

Implement GitHub issue #$ARGUMENTS. You are the orchestrator. You start the agents below with the Agent tool, give each one the context it needs, and pass the results between them. You do not write the code yourself.

Each agent starts without your context. Give it the issue number, the branch name, the worktree path, and the facts it needs from the earlier steps.

## Agents

| Agent | Model | Job |
|---|---|---|
| Git agent | `haiku` | Branch, worktree, push, pull request, review request. |
| Implementer | `opus` | Writes the code in the worktree. Commits often. |
| Code reviewer | `opus` | Challenges the implementer's choices. |
| Security reviewer | `opus` | Runs the built-in security review. |

Start every agent with `subagent_type: general-purpose` and the model in this table.

## Procedure

### 1. Read the issue

Run `gh issue view $ARGUMENTS --json number,title,body,issueType,state`.

- If the issue is not open, stop and tell the user.
- If the type is not Task or Bug, stop and tell the user. Implementation work is only in Task and Bug issues (see `CLAUDE.md`).

Choose a short branch name: `<number>-<short-kebab-title>`.

### 2. Git agent: branch and worktree

Start the git agent. Tell it to do these steps:

1. Create the remote branch from the issue, so that GitHub links them: `gh issue develop <number> --name <branch> --base main`.
2. Fetch the branch: `git fetch origin <branch>`.
3. Make the worktree: `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
4. Report the worktree path.

If the branch or the worktree exists already, the agent must use it and must not make a second one.

### 3. Implementer

Start the implementer. Tell it these rules:

- First, call the Skill tool with `ponytail:ponytail`. The user asked for ponytail for this agent.
- Work only in the worktree. Never edit the main clone at `/home/charles/src/usdeed`.
- Follow `CLAUDE.md` in the worktree.
- Configure a build directory in the worktree, build, and fix all new compiler warnings. If tests exist, run them.
- Commit after each step that builds. Use small commits with clear messages. Do not push.
- If the issue does not answer a design question, stop and report the question. Do not guess.
- At the end, report the commits, what was skipped, and what was not tested.

If the implementer reports an open question, ask the user, then send the answer to the implementer with SendMessage.

### 4. Reviews

When the implementer is done, start the two reviewers at the same time. They only read and report. They do not edit files.

Code reviewer. Tell it these rules:

- Review the diff `git diff main...HEAD` in the worktree, and read the code around it.
- Challenge each choice of the implementer. Ask if a simpler change solves the issue.
- Look for code repetition, abstractions that are not necessary, indirection, and code that the issue did not ask for. The project wants direct code that does only what is necessary.
- Check that the change solves the issue, and that it keeps the patterns of the PoC.
- Report each finding with the file, the line, the problem, and the simpler alternative.

Security reviewer. Tell it these rules:

- Work in the worktree.
- Call the Skill tool with `security-review`, and report its findings.

### 5. Fix round

Send the findings of the two reviewers to the implementer with SendMessage. The implementer fixes the findings that it agrees with, commits, and explains why it rejects the others.

Do one fix round only. Keep the findings that are not fixed for the pull request description.

### 6. Git agent: pull request

Start the git agent again. Tell it to do these steps:

1. Push the branch: `git push origin <branch>`.
2. Open the pull request: `gh pr create --base main --head <branch>`. The title is semantic, for example `fix: ...` or `feat: ...`. The body contains `Closes #<number>`, a short summary of the change, the review findings that are not fixed, and what was not tested.
3. Request a review from `charlesfleche`: `gh pr edit <pr> --add-reviewer charlesfleche`. GitHub does not let the author of a pull request review it. If GitHub refuses, run `gh pr edit <pr> --add-assignee charlesfleche` instead.
4. Report the pull request URL.

### 7. Report

Tell the user the pull request URL, the review findings that are not fixed, and what was not tested. Do not merge the pull request.
