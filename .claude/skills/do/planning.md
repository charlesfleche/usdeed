# Plan a Feature

The Feature has no Task yet, or its planning is not complete. This session makes the plan with the user. Its result is a plan file on the Feature branch, a series of Task issues in the Feature, and a draft pull request for the Feature. Do not write code. Another session does the implementation.

If `printenv USDEED_BACKGROUND` gives `1`, the session is a background session: read "Background session" before step 1. Else the session is interactive: the user answers in the terminal, and the rules of `SKILL.md` about non-interactive sessions, agents, questions, and errors do not apply here.

## 1. Check the model

Opus does the planning, in this session and not in an agent. If you are not an Opus model, ask the user to run `/model opus` and then `/do <number>` again, and stop.

## 2. Prepare

Read the Feature with the command of step 1 in `SKILL.md`, and follow what it says for an issue of a stranger. Read its comments with the command of "Read the conversation". Use no other command: it can show the text of strangers. Read the code that it affects. Look up the facts yourself, and ask the user only for decisions. Do not ask again what the comments of earlier sessions give as decided.

If the Feature branch has the plan file (see step 5), the user approved the plan, and an earlier session stopped in steps 5 to 7. Skip steps 3 and 4, and create only what is missing:

- The worktree: if its folder exists, do not add it. Run `git -C <worktree> pull --ff-only`, and push the commits that are not on GitHub.
- The plan file: do not write it again.
- The Tasks: a Task exists if a sub-issue has the title that the plan gives it.

## 3. Grill the user

Call the Skill tool with `mattpocock-skills:grilling`, and follow it. It is the body of the `grill-me` skill, which only the user can call. The user asked for it for the planning of each Feature, so the restriction in the user's `CLAUDE.md` is satisfied.

The purpose is to bounce implementation ideas together. Propose alternatives with their trade-offs, and challenge the ideas of the user and your own.

Continue until the user confirms that you agree on the plan.

## 4. Agree on the Tasks

Divide the plan into Tasks. Each Task is one step that builds, and that the user can review alone: usually one commit in the pull request of the Feature. Put the Tasks in the order of implementation. Prefer Tasks that do not depend on each other.

Show the list to the user: the title, one line of content, and the dependencies of each Task. Create the issues only after the user agrees.

## 5. Write the plan

Write the plan in `docs/plans/PLAN-<feature>-<short_description>.md`. In the file name, `<feature>` is the number of the Feature with four digits, for example `docs/plans/PLAN-0004-poc_cleanup.md`. The branch names do not have padding. The plan gives the goal, the design decisions with their reasons, the alternatives that were rejected, and the Tasks, with their titles and dependencies, in the order of implementation.

The plan is on the Feature branch, where all the Tasks are done. The pull request of the Feature brings it to `main`.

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

`<title>` follows "Pull request titles" in `SKILL.md`. The body has `Closes #<number>` for the Feature only, then a short summary, the path of the plan file, and the list of the Tasks without a closing keyword: GitHub moves each issue of a `Closes` line to "In progress". The last step of the implementation adds the `Closes` lines of the Tasks.

Then post the handoff comment with `gh pr comment <pr> --body-file -`. Its first line is `<!-- claude:end <id> ... -->`, with the ids of the comments on the Feature that the plan covers. It says that the plan is ready, that the implementation did not start, and which Task is first. Add only the context that the plan does not have.

Then set the status of the Feature to "Backlog" (see "Issue status" in `SKILL.md`). Do this after you open the pull request, because its `Closes` line moves the Feature to "In progress". The user moves the Feature from "Backlog" to "Todo" to start the implementation.

Give the user the links of the pull request and of the Tasks. The session is then done. Do not start the implementation.

## Background session

Nobody answers in the terminal: never wait for an answer. The rules of `SKILL.md` about comment markers and errors apply. No pull request exists yet, so all the comments go on the Feature issue.

At step 1, if you are not an Opus model, do "Errors" in `SKILL.md`: `needs_plan()` in `tools/githubhooks/run.py` chose the wrong model.

Steps 3 and 4 happen in comments. Use the method of the grilling skill, but post each round as one comment with `gh issue comment <feature> --body-file -`, and end the session. The first line of the comment is `<!-- claude:question <id> ... -->`, with the ids of the new input that this session handled. The next session has no memory of this one, so the comment gives:

- **Decided**: each decision of all the rounds, one line each, with its reason and the rejected alternative.
- **Facts**: what you looked up that the next session needs.
- **Questions**: the round, in the format of the grilling skill. Do not use a question number again.

Find where the planning is from all the comments, not only from the new input. A later answer replaces an earlier one, and a question that depends on a changed decision has no answer any more. Use the first case that applies:

1. No question comment: post the first round.
2. The new input only asks questions: answer with a reply (see "Reply" in `SKILL.md`), and end the session. In the other cases, answer the questions of the user in the next question comment.
3. The user asks for a change of the posted plan, also in an approval ("yes, but ..."): this is not an approval. Post the changed plan, or a round if the change opens a question.
4. The user approved the last posted plan, in a later comment: do steps 5 to 7.
5. Some questions have no answer: ask only these again.
6. The design tree has more questions: post the next round.
7. Else, post the plan, as the plan file will give it (see step 5), and ask for the approval. The first line is the same as for a round.

Never post the same question comment twice: if nothing changed, end the session without a comment.
