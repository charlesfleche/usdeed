#!/usr/bin/env bash
# Finish the work on an issue: push, update the pull request, mark it as ready,
# request the review, set the status, and post the end comment.
#
# Usage: finish.sh <number> <pr> <title> <<'EOT'
# <body of the pull request>
# <!-- claude:end <id> ... -->
# <rest of the end comment>
# EOT
# Run it from the session clone. It never merges.
set -euo pipefail

if (($# != 3)); then
  echo "usage: finish.sh <number> <pr> <title> < <body and end comment>" >&2
  exit 2
fi
number=$1 pr=$2 title=$3

input=$(cat)
# The end comment starts at the first line with its marker.
body=$(sed '/^<!-- claude:end/,$d' <<<"$input")
comment=$(sed -n '/^<!-- claude:end/,$p' <<<"$input")
if [[ -z ${body//[[:space:]]/} || -z $comment ]]; then
  echo "finish.sh: give the body, then the end comment with its marker" >&2
  exit 2
fi

branch=$(gh pr view "$pr" --json headRefName --jq .headRefName)
if [[ $branch == main ]]; then
  echo "finish.sh: the branch of the pull request is main" >&2
  exit 2
fi
git -C "/home/charles/src/usdeed-worktrees/$branch" push origin "$branch"

gh pr edit "$pr" --title "$title" --body-file - <<<"$body"
gh pr ready "$pr"
# GitHub refuses a review request to the author of the pull request.
gh pr edit "$pr" --add-reviewer charlesfleche ||
  gh pr edit "$pr" --add-assignee charlesfleche
# "In review", see "Issue status" in SKILL.md.
gh api graphql -F query=@.claude/skills/do/set-status.graphql \
  -f issue="$(gh issue view "$number" --json id --jq .id)" -f status=IS_kgAI
gh pr comment "$pr" --body-file - <<<"$comment"
