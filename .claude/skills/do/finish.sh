#!/usr/bin/env bash
# Finish a round of work: push, open or update the pull request, mark it as
# ready, request the review, set the status of the issues, and post the end
# comment with its screenshots. The push runs the pre-push hook.
#
# Usage: finish.sh <branch> <title> <issue>... <<'EOT'
# <body of the pull request>
# <!-- claude:end <id> ... -->
# <rest of the end comment>
# EOT
# <issue>...: all the open issues that the pull request resolves. The script puts
# their "Closes" lines before the body.
# Run it from the session clone. It never merges, and never forces a push.
set -euo pipefail

if (($# < 3)); then
  echo "usage: finish.sh <branch> <title> <issue>... < <body and end comment>" >&2
  exit 2
fi
branch=$1 title=$2
shift 2
for issue in "$@"; do
  if [[ ! $issue =~ ^[0-9]+$ ]]; then
    echo "finish.sh: not an issue number: $issue" >&2
    exit 2
  fi
done
# Never main: this script pushes.
if [[ ! $branch =~ ^([0-9]+-[^/]+|bugs/[^/]+|dev/[0-9]+-[^/]+/(main|[0-9]+-[^/]+))$ ]]; then
  echo "finish.sh: not a branch name of CLAUDE.md: $branch" >&2
  exit 2
fi

input=$(cat)
# The end comment starts at the first line with its marker.
body=$(sed '/^<!-- claude:end/,$d' <<<"$input")
comment=$(sed -n '/^<!-- claude:end/,$p' <<<"$input")
if [[ -z ${body//[[:space:]]/} || -z $comment ]]; then
  echo "finish.sh: give the body, then the end comment with its marker" >&2
  exit 2
fi
body="$(printf 'Closes #%s\n' "$@")

$body"

worktree=/home/charles/src/usdeed-worktrees/$branch
if [[ -n $(git -C "$worktree" status --porcelain) ]]; then
  echo "finish.sh: changes are not committed in $worktree" >&2
  exit 1
fi
git -C "$worktree" push origin "$branch"

pr=$(gh pr list --head "$branch" --state open --json number --jq '.[0].number // empty')
if [[ -z $pr ]]; then
  pr=$(gh pr create --draft --base main --head "$branch" --title "$title" \
    --body-file - <<<"$body")
  pr=${pr##*/}
else
  gh pr edit "$pr" --title "$title" --body-file - <<<"$body"
fi
gh pr ready "$pr"
# GitHub refuses a review request to the author of the pull request.
gh pr edit "$pr" --add-reviewer charlesfleche ||
  gh pr edit "$pr" --add-assignee charlesfleche
# "In review", see "Issue status" in SKILL.md. After the "Closes" lines: GitHub
# moves their issues to "In progress".
for issue in "$@"; do
  gh api graphql -F query=@.claude/skills/do/set-status.graphql \
    -f issue="$(gh issue view "$issue" --json id --jq .id)" -f status=IS_kgAI
done
# The screenshots of "Screenshots" in SKILL.md, and no other file: the images
# are public.
mapfile -t images < <(grep -oP \
  '\]\(\K/tmp/usdeed-screenshots/([0-9]+|bugs)/(before|after)\.png(?=\))' <<<"$comment")
gh pr comment "$pr" "${images[@]/#/--attach=}" --body-file - <<<"$comment"
echo "pull request: $pr"
