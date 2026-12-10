---
name: do
description: Implement a GitHub Task or Bug issue of this repository with a team of agents (git, implementation, code review, security review), from the branch to the pull request. Starts new work or resumes it.
argument-hint: <issue number>
disable-model-invocation: true
---

# /do

Implement GitHub issue #$ARGUMENTS. You are the orchestrator. You start the agents below with the Agent tool, give each one the context it needs, and pass the results between them. You do not write the code yourself.

## Rules

- The session is usually not interactive. Nobody answers in the terminal, and nobody approves permission prompts. Never wait for an answer from the user.
- The user answers only on GitHub. When the work needs the user's input, post the questions on the pull request and end the session (see "Questions"). A webhook starts `/do` again later, and the work resumes.
- When the session cannot continue, post an error comment and end the session (see "Errors").
- The session starts in the main clone `/home/charles/src/usdeed`. Run every command from there. Never use `cd`.
- In a worktree, run git with `git -C <worktree> ...`. Give absolute paths to files and to `cmake`. Push with `git -C <worktree> push origin <branch>`.
- Never edit the main clone. All changes go in the worktree.
- Each agent starts without your context. Give it the issue number, the branch name, the worktree path, the rules of this section, and the facts it needs from the earlier steps.
- Use the same implementer and the same reviewers for the whole session. Continue them with SendMessage. Do not start new ones.
- The repository is `charlesfleche/usdeed`. The user is `charlesfleche`. Worktrees are in `/home/charles/src/usdeed-worktrees/<branch>`.
- Write multi-line comment and pull request bodies on standard input: `gh pr comment <pr> --body-file - <<'EOF' ... EOF`. Do not write temporary files.

## Agents

Start every agent with `subagent_type: general-purpose` and the model in this table.

| Agent | Model | Job |
|---|---|---|
| Git agent | `haiku` | All git and GitHub writes: branch, worktree, push, labels, comments, pull request. |
| Implementer | `opus` | Writes the code in the worktree. Commits often. |
| Code reviewer | `opus` | Challenges the implementer's choices. |
| Security reviewer | `opus` | Runs the built-in security review. |

## Comment markers

Every comment that this skill posts on GitHub starts with an HTML marker on its first line. The user cannot see it, but the skill can find it.

- `<!-- claude:question -->` starts a question comment.
- `<!-- claude:error -->` starts an error comment. The pull request then has the label `help wanted`.
- `<!-- claude:end -->` starts the comment that ends a session.

A comment without a marker comes from the user.

## Issue status

GitHub issues have a built-in status. To set it, get the issue node ID with `gh issue view <number> --json id -q .id`, then run:

```sh
gh api graphql -F query=@.claude/skills/do/set-status.graphql -f issue=<issue node id> -f status=<status id>
```

The status IDs of this repository: "In progress" is `IS_kgAE`. "In review" is `IS_kgAI`.

## Procedure

### 1. Read the issue

Run `gh issue view $ARGUMENTS --json number,title,body,issueType,state`.

- If the issue is not open, stop.
- If the type is not Task or Bug, stop. Implementation work is only in Task and Bug issues (see `CLAUDE.md`).

Set the issue status to "In progress" (see "Issue status"). Do this yourself, before you start an agent.

Find the work that exists for the issue:

```sh
gh api graphql -F query=@.claude/skills/do/find-work.graphql -F number=$ARGUMENTS
```

- If `closedByPullRequestsReferences` has an open pull request, the work is in progress. Its branch is `headRefName`. Go to step 3. When a pull request exists, GitHub removes the link between the issue and the branch, so `linkedBranches` is then empty.
- Else, if `linkedBranches` has a branch, the work is in progress, but the pull request does not exist yet. Go to step 3.
- Else, the work is new. Go to step 2.

Never run `gh issue develop` for an issue that has work in progress. It fails when the branch exists.

### 2. New work: git agent

Choose a branch name: `<number>-<short-kebab-title>`. Start the git agent, and tell it to do these steps:

1. Create the remote branch from the issue, so that GitHub links them: `gh issue develop <number> --name <branch> --base main`.
2. Fetch the branch, and make the worktree: `git fetch origin <branch>`, then `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
3. Make an empty commit: `git -C <worktree> commit --allow-empty -m "Start work on #<number>"`. Push it: `git -C <worktree> push origin <branch>`.
4. Open a draft pull request: `gh pr create --draft --base main --head <branch> --title "<issue title>" --body "Closes #<number>"`.
5. Report the worktree path and the pull request number.

The draft pull request exists from the start, so that questions and errors always have a place.

Go to step 4.

### 3. Work in progress: read the pull request

1. If the worktree does not exist, tell the git agent to fetch the branch and make the worktree from it. Then tell it to run `git -C <worktree> pull --ff-only`, and to push commits of the worktree that are not on GitHub: `git -C <worktree> push origin <branch>`.
2. If no pull request exists, tell the git agent to do steps 3 to 5 of step 2. A new pull request has no input yet: go to step 4.
   Else, read its labels: `gh pr view <pr> --json labels`.
3. Read all the conversation: `gh pr view <pr> --json comments,reviews`, and the inline review comments: `gh api repos/charlesfleche/usdeed/pulls/<pr>/comments`.
4. Find the last comment with `<!-- claude:end -->` or `<!-- claude:error -->`. The new input is every comment, review, and inline comment from `charlesfleche` after it.
5. If the pull request has the label `question`:
   - Find the question comments of the last session. Make sure that the new input answers each one.
   - If one question has no answer, end the session now. Do not post a comment. A later answer starts `/do` again.
   - If all the questions have an answer, tell the git agent to remove the label: `gh pr edit <pr> --remove-label question`.
6. If the pull request has the label `help wanted`, the last session stopped on an error, and the user started this session after giving the help. Tell the git agent to remove the label: `gh pr edit <pr> --remove-label "help wanted"`. If the error happens again, "Errors" adds the label again.
7. Give the new input to the implementer in step 4. The implementer must address each answer and each review comment.

### 4. Implementer

Start the implementer. Tell it these rules:

- First, call the Skill tool with `ponytail:ponytail`. The user asked for ponytail for this agent.
- Follow `CLAUDE.md` in the worktree, and the rules of this skill about `cd`, `git -C`, and absolute paths.
- Configure a build directory in the worktree: `cmake -S <worktree> -B <worktree>/build -DCMAKE_BUILD_TYPE=Debug -DUSD_ROOT=<usd root>`. `<usd root>` is the most recent OpenUSD install: find it with `ls -d /home/charles/opt/OpenUSD-v*/ | sort -V | tail -1`. Build with `cmake --build <worktree>/build -j`. Fix all new compiler warnings. If tests exist, run them.
- Commit after each step that builds, with `git -C <worktree> add` and `git -C <worktree> commit`. Use small commits with clear messages. Do not push.
- Address each answer and each review comment of the user that you receive.
- Change only what the issue asks (see "Scope" in `CLAUDE.md`). If you find a problem outside the issue, do not fix it. Report it with the file, the line, and the problem.
- If the issue or the user's answers do not answer a design question, do not guess. Continue the parts that do not depend on the answer. Then report all the questions together.
- If a command is refused or fails and you cannot continue, stop and report the command and the exact error.
- At the end, report the commits, the open questions, what was skipped, and what was not tested.

If the implementer reports questions, go to "Questions". If it reports a blocking error, go to "Errors".

### 5. Reviews

When the implementer is done, start the two reviewers at the same time. They only read and report. They do not edit files.

Code reviewer. Tell it these rules:

- Review the diff `git -C <worktree> diff main...HEAD`, and read the code around it.
- Challenge each choice of the implementer. Ask if a simpler change solves the issue.
- Look for code repetition, abstractions that are not necessary, indirection, and code that the issue did not ask for. The project wants direct code that does only what is necessary.
- Make sure that the change solves the issue, and that it keeps the patterns of the PoC.
- Report each finding with the file, the line, the problem, and the simpler alternative.

Security reviewer. Tell it these rules:

- Call the Skill tool with `security-review`, and follow its method.
- The skill runs git in the main clone, not in the worktree. Ignore its git status, file list, commit list, and diff. Use the worktree instead: `git -C <worktree> diff main...HEAD` and `git -C <worktree> log --oneline main..HEAD`.
- Report each finding with the file, the line, and the problem, or say clearly that there are no findings.

### 6. Agreement loop

The implementer and the reviewers work until they agree.

1. Sort the findings. A finding is out of scope if it is outside the issue, and the issue can be done without its fix (see "Scope" in `CLAUDE.md`). Problems outside the issue that the implementer reported are out of scope too. Do not send these to the implementer. Collect them for "Out-of-scope findings" in step 7.
2. Send all the open findings in scope to the implementer with SendMessage. The implementer fixes each finding that it agrees with and commits. For each other finding, it explains why it does not agree.
3. Send the implementer's answer to the reviewer of each finding with SendMessage. The reviewer marks each finding as resolved, or explains why it is still open.
4. If findings in scope are still open, do step 2 again.

The implementer and the reviewers do not agree on a finding if it is still open after three rounds. Make each such finding a question. The question gives the two positions in short form. Go to "Questions".

When no finding is open, go to step 7.

### 7. Finish

Start the git agent, and tell it to do these steps:

1. Push the branch.
2. For each out-of-scope finding, create a Bug issue. It stays in the backlog, which is the default status of a new issue. The body gives the file, the line, the problem, and the pull request where it was found:
   `gh api graphql -F query=@.claude/skills/do/create-issue.graphql -f title=<title> -f type=IT_kwDOACccGs4Cj7YE -F body=@- <<'EOF' ... EOF`
3. Update the pull request body with `gh pr edit <pr> --body-file -`. The body contains `Closes #<number>`, a short summary of the change, the review findings and how they were resolved, the new issues of the out-of-scope findings, and what was not tested.
4. Give the pull request a semantic title, for example `fix: ...` or `feat: ...`, with `gh pr edit <pr> --title`.
5. Mark the pull request as ready: `gh pr ready <pr>`.
6. Request a review: `gh pr edit <pr> --add-reviewer charlesfleche`. GitHub does not let the author of a pull request review it. If GitHub refuses, run `gh pr edit <pr> --add-assignee charlesfleche` instead.
7. Set the issue status to "In review" (see "Issue status").
8. Post the end comment: `<!-- claude:end -->` followed by one line that says the work is ready for review.

Do not merge the pull request.

## Questions

Do this when the work needs the user's input. Collect all the questions of the session first, then post them together.

Start the git agent, and tell it to do these steps:

1. Push the branch, so that the user can see the current work.
2. Post one comment for each question with `gh pr comment <pr> --body-file -`. Each comment starts with `<!-- claude:question -->`. It gives the context, the question, and the options with a recommendation.
3. Add the label `question`: `gh pr edit <pr> --add-label question`.
4. Post the end comment: `<!-- claude:end -->` followed by one line that says the session waits for the answers.

Then end the session immediately.

## Errors

Do this when the session cannot continue: a command is refused, a tool fails, or an agent reports a blocking error. Do not try to work around a refused permission.

Post the error comment yourself, not with an agent, because the agent can be the part that fails.

1. If commits exist that are not pushed, push the branch.
2. Post one comment on the pull request with `gh pr comment <pr> --body-file -`. If no pull request exists, post it on the issue with `gh issue comment <number> --body-file -`. The comment starts with `<!-- claude:error -->`. It gives the step that failed, the command, the exact error, what is done, and what the user must do.
3. If a pull request exists, add the label `help wanted`: `gh pr edit <pr> --add-label "help wanted"`.

Then end the session immediately. The next `/do` starts after the error comment.
