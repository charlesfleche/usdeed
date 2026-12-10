---
name: do
description: Implement a GitHub Task or Bug issue of this repository with a team of agents (git, implementation, code review, security review), from the branch to the pull request. Starts new work or resumes it.
argument-hint: <issue number>
disable-model-invocation: true
---

# /do

Implement GitHub issue #$ARGUMENTS. You are the orchestrator. You start the agents below with the Agent tool, give each one the context it needs, and pass the results between them. You do not write the code yourself.

## Rules

- The session is usually not interactive. Nobody answers in the terminal. Never wait for an answer from the user.
- The user answers only in the pull request. When the work needs the user's input, post the questions on the pull request and end the session (see "Questions"). A webhook starts `/do` again later, and the work resumes.
- Each agent starts without your context. Give it the issue number, the branch name, the worktree path, and the facts it needs from the earlier steps.
- Use the same implementer and the same reviewers for the whole session. Continue them with SendMessage. Do not start new ones.
- The repository is `charlesfleche/usdeed`. The user is `charlesfleche`. Worktrees are in `/home/charles/src/usdeed-worktrees/<branch>`.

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
- `<!-- claude:end -->` starts the comment that ends a session.

A comment without a marker comes from the user.

## Procedure

### 1. Read the issue

Run `gh issue view $ARGUMENTS --json number,title,body,issueType,state,labels`.

- If the issue is not open, stop.
- If the type is not Task or Bug, stop. Implementation work is only in Task and Bug issues (see `CLAUDE.md`).

Find the branch that is linked to the issue: `gh issue develop --list $ARGUMENTS`.

- If no branch is linked, the work is new. Go to step 2.
- If a branch is linked, the work is in progress. Go to step 3.

### 2. New work: git agent

Choose a branch name: `<number>-<short-kebab-title>`. Start the git agent, and tell it to do these steps:

1. Set the issue status to "In progress". GitHub issues have a built-in status, and the ID of "In progress" in this repository is `IS_kgAE`. Get the issue node ID with `gh issue view <number> --json id -q .id`, then run:
   `gh api graphql -f query='mutation($i:ID!){setIssueStatus(input:{issueId:$i,statusId:"IS_kgAE"}){issue{number}}}' -f i=<issue node id>`.
   To list the status IDs again, run `gh api graphql -f query='{repository(owner:"charlesfleche",name:"usdeed"){planningStatuses(first:20){nodes{id name}}}}'`.
2. Create the remote branch from the issue, so that GitHub links them: `gh issue develop <number> --name <branch> --base main`.
3. Fetch the branch, and make the worktree: `git fetch origin <branch>`, then `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
4. In the worktree, make an empty commit `Start work on #<number>` with `git commit --allow-empty`, and push it.
5. Open a draft pull request: `gh pr create --draft --base main --head <branch>`. The body contains `Closes #<number>`.
6. Report the worktree path and the pull request number.

The draft pull request exists from the start, so that questions always have a place.

Go to step 4.

### 3. Work in progress: read the pull request

1. If the worktree does not exist, tell the git agent to make it from the linked branch. Then tell it to run `git pull` in the worktree.
2. Find the pull request: `gh pr list --head <branch> --state open --json number,labels`.
3. Read all the conversation: `gh pr view <pr> --json comments,reviews`, and the inline review comments: `gh api repos/charlesfleche/usdeed/pulls/<pr>/comments`.
4. Find the last comment with `<!-- claude:end -->`. The new input is every comment, review, and inline comment from `charlesfleche` after it.
5. If the pull request has the label `question`:
   - Find the question comments of the last session. Make sure that the new input answers each one.
   - If one question has no answer, end the session now. Do not post a comment. A later answer starts `/do` again.
   - If all the questions have an answer, tell the git agent to remove the label: `gh pr edit <pr> --remove-label question`.
6. Give the new input to the implementer in step 4. The implementer must address each answer and each review comment.

### 4. Implementer

Start the implementer. Tell it these rules:

- First, call the Skill tool with `ponytail:ponytail`. The user asked for ponytail for this agent.
- Work only in the worktree. Never edit the main clone at `/home/charles/src/usdeed`.
- Follow `CLAUDE.md` in the worktree.
- Configure a build directory in the worktree, build, and fix all new compiler warnings. If tests exist, run them.
- Commit after each step that builds. Use small commits with clear messages. Do not push.
- Address each answer and each review comment of the user that you receive.
- If the issue or the user's answers do not answer a design question, do not guess. Continue the parts that do not depend on the answer. Then report all the questions together.
- At the end, report the commits, the open questions, what was skipped, and what was not tested.

If the implementer reports questions, go to "Questions".

### 5. Reviews

When the implementer is done, start the two reviewers at the same time. They only read and report. They do not edit files.

Code reviewer. Tell it these rules:

- Review the diff `git diff main...HEAD` in the worktree, and read the code around it.
- Challenge each choice of the implementer. Ask if a simpler change solves the issue.
- Look for code repetition, abstractions that are not necessary, indirection, and code that the issue did not ask for. The project wants direct code that does only what is necessary.
- Make sure that the change solves the issue, and that it keeps the patterns of the PoC.
- Report each finding with the file, the line, the problem, and the simpler alternative.

Security reviewer. Tell it these rules:

- Work in the worktree.
- Call the Skill tool with `security-review`, and report its findings.

### 6. Agreement loop

The implementer and the reviewers work until they agree.

1. Send all the open findings to the implementer with SendMessage. The implementer fixes each finding that it agrees with and commits. For each other finding, it explains why it does not agree.
2. Send the implementer's answer to the reviewer of each finding with SendMessage. The reviewer marks each finding as resolved, or explains why it is still open.
3. If findings are still open, do step 1 again.

The implementer and the reviewers do not agree on a finding if it is still open after three rounds. Make each such finding a question. The question gives the two positions in short form. Go to "Questions".

When no finding is open, go to step 7.

### 7. Finish

Start the git agent, and tell it to do these steps:

1. Push the branch.
2. Update the pull request body with `gh pr edit <pr> --body-file <file>`. The body contains `Closes #<number>`, a short summary of the change, the review findings and how they were resolved, and what was not tested.
3. Give the pull request a semantic title, for example `fix: ...` or `feat: ...`, with `gh pr edit <pr> --title`.
4. Mark the pull request as ready: `gh pr ready <pr>`.
5. Request a review: `gh pr edit <pr> --add-reviewer charlesfleche`. GitHub does not let the author of a pull request review it. If GitHub refuses, run `gh pr edit <pr> --add-assignee charlesfleche` instead.
6. Post the end comment: `<!-- claude:end -->` followed by one line that says the work is ready for review.

Do not merge the pull request.

## Questions

Do this when the work needs the user's input. Collect all the questions of the session first, then post them together.

Start the git agent, and tell it to do these steps:

1. Push the branch, so that the user can see the current work.
2. Post one comment for each question with `gh pr comment <pr> --body-file <file>`. Each comment starts with `<!-- claude:question -->`. It gives the context, the question, and the options with a recommendation.
3. Add the label `question`: `gh pr edit <pr> --add-label question`.
4. Post the end comment: `<!-- claude:end -->` followed by one line that says the session waits for the answers.

Then end the session immediately.
