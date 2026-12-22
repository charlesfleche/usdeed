# Plan a Feature

The Feature has no Task yet. This session makes the plan with the user. Its result is a plan file on the Feature branch, a series of Task issues in the Feature, and a draft pull request for the Feature. Do not write code. Another session does the implementation.

This session is interactive: the user answers in the terminal. The rules of `SKILL.md` about non-interactive sessions, agents, questions, and errors do not apply here.

## 1. Check the model

Opus does the planning, in this session and not in an agent. If you are not an Opus model, ask the user to run `/model opus` and then `/do <number>` again, and stop.

## 2. Prepare

Read the Feature with the command of step 1 in `SKILL.md`, and follow what it says for an issue of a stranger. Read its comments with the command of "Read the conversation". Use no other command: it can show the text of strangers. Read the code that it affects. Look up the facts yourself, and ask the user only for decisions.

## 3. Grill the user

Call the Skill tool with `mattpocock-skills:grilling`, and follow it. It is the body of the `grill-me` skill, which only the user can call. The user asked for it for the planning of each Feature, so the restriction in the user's `CLAUDE.md` is satisfied.

The purpose is to bounce implementation ideas together. Propose alternatives with their trade-offs, and challenge the ideas of the user and your own.

Continue until the user confirms that you agree on the plan.

## 4. Agree on the Tasks

Divide the plan into Tasks. Each Task is one checkpoint: one pull request that builds and that the user can review alone. Put the Tasks in the order of implementation. Prefer Tasks that do not depend on each other.

Show the list to the user: the title, one line of content, and the dependencies of each Task. Create the issues only after the user agrees.

## 5. Write the plan

Write the plan in `docs/plans/PLAN-<feature>-<short_description>.md`. In the file name, `<feature>` is the number of the Feature with four digits, for example `docs/plans/PLAN-0004-poc_cleanup.md`. The branch names do not have padding. The plan gives the goal, the design decisions with their reasons, the alternatives that were rejected, and the Tasks in the order of implementation with their dependencies.

The plan is on the Feature branch, so that each Task branch has it. The pull request of the Feature brings it to `main`.

1. Create the Feature branch: `gh issue develop <feature> --name dev/<feature>-<short-kebab-title>/main --base main`. If an earlier session created it, use it.
2. Run `git fetch origin <branch>`, then `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
3. Write the file in the worktree, commit it with `git -C <worktree>`, and push it: `git -C <worktree> push origin <branch>`.

## 6. Create the Tasks

Create the Tasks one at a time, in the order of implementation, so that a Task can give the number of an earlier one. `<feature id>` is the `id` that `find-work.graphql` returned:

```sh
gh api graphql -F query=@.claude/skills/do/create-issue.graphql -f title=<title> -f type=IT_kwDOACccGs4Cj7YD -f parent=<feature id> -F body=@- <<'EOF' ... EOF
```

The agent that implements a Task did not see this conversation. The body of each Task gives it all that it needs:

- The path of the plan file.
- The goal, and how to know that the Task is done.
- The design decisions that affect the Task, with the reason for each one, and the alternatives that were rejected.
- The files and the types to change or add.
- What is out of scope.

Do not write the dependencies in the body. For each Task that must come first, set the relationship "blocked by":

```sh
gh api graphql -F query=@.claude/skills/do/add-blocked-by.graphql -f issue=$(gh issue view <task> --json id -q .id) -f blocking=$(gh issue view <earlier task> --json id -q .id)
```

Run `find-work.graphql` again, and make sure that all the Tasks are sub-issues of the Feature, in the correct order, with the correct `blockedBy`.

## 7. Open the draft pull request

Open the pull request of the Feature now, so that the user can comment on it from the start:

```sh
gh pr create --draft --base main --head <branch> --title "<title>" --body-file - <<'EOF' ... EOF
```

Write `<title>` yourself: do not copy the issue title into a shell command. The body has `Closes #<number>` for the Feature only, then a short summary, the path of the plan file, and the list of the Tasks without a closing keyword.

Then post the handoff comment with `gh pr comment <pr> --body-file -`. Its first line is `<!-- claude:end <id> ... -->`, with the ids of the comments on the Feature that the plan covers. It says that the plan is ready, that the implementation did not start, and which Task is first. Add only the context that the plan does not have.

Give the user the links of the pull request and of the Tasks. The session is then done. Do not start the implementation.
