#!/usr/bin/env bash
# Make what is missing for the work on an issue: the branch, the worktree, and
# the draft pull request. Print the worktree and the pull request.
#
# Usage: start.sh <number> <branch> <base> <title> <first line of the body>
# The branch starts from <base>. Run it from the session clone.
set -euo pipefail

if (($# != 5)); then
  echo "usage: start.sh <number> <branch> <base> <title> <first line>" >&2
  exit 2
fi
number=$1 branch=$2 base=$3 title=$4 first_line=$5

# Never main: this script pushes.
if [[ ! $branch =~ ^([0-9]+-[^/]+|dev/[0-9]+-[^/]+/(main|[0-9]+-[^/]+))$ ]]; then
  echo "start.sh: not a branch name of CLAUDE.md: $branch" >&2
  exit 2
fi
worktree=/home/charles/src/usdeed-worktrees/$branch

if [[ -z $(git ls-remote --heads origin "refs/heads/$branch") ]]; then
  gh issue develop "$number" --name "$branch" --base "$base" >&2
fi
git fetch --quiet origin "$branch" "$base"
if [[ -d $worktree ]]; then
  git -C "$worktree" pull --quiet --ff-only origin "$branch" >&2
else
  git worktree add "$worktree" "$branch" >&2
fi

# The worktree can belong to another clone, so it fetches too.
git -C "$worktree" fetch --quiet origin "$branch" "$base"
pr=$(gh pr list --head "$branch" --state open --json number --jq '.[0].number // empty')
if [[ -z $pr && $(git -C "$worktree" rev-list --count "origin/$base..HEAD") == 0 ]]; then
  # GitHub refuses a pull request without a commit.
  git -C "$worktree" commit --quiet --allow-empty -m "Start work on #$number"
fi
if [[ $(git -C "$worktree" rev-list --count "origin/$branch..HEAD") != 0 ]]; then
  git -C "$worktree" push --quiet origin "$branch" >&2
fi
if [[ -z $pr ]]; then
  pr=$(gh pr create --draft --base "$base" --head "$branch" --title "$title" \
    --body "$first_line")
  pr=${pr##*/}
fi

echo "worktree: $worktree"
echo "pull request: $pr"
