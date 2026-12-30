#!/usr/bin/env bash
# Make what is missing for the work: the branch and the worktree. Print the
# worktree, the open pull request, and the state of the commits. It never pushes:
# a commit that is on GitHub cannot change any more.
#
# Usage: start.sh <number>|bugs <branch>
# A new branch starts from main. Run it from the session clone.
set -euo pipefail

if (($# != 2)); then
  echo "usage: start.sh <number>|bugs <branch>" >&2
  exit 2
fi
number=$1 branch=$2

if [[ ! $branch =~ ^([0-9]+-[^/]+|bugs/[^/]+|dev/[0-9]+-[^/]+/(main|[0-9]+-[^/]+))$ ]]; then
  echo "start.sh: not a branch name of CLAUDE.md: $branch" >&2
  exit 2
fi
worktree=/home/charles/src/usdeed-worktrees/$branch

on_github() { [[ -n $(git ls-remote --heads origin "refs/heads/$branch") ]]; }

# GitHub links a branch to one issue only, so the branch of the Bugs has no link.
# finish.sh creates it on GitHub.
if [[ $number != bugs ]] && ! on_github; then
  gh issue develop "$number" --name "$branch" --base main >&2
fi
git fetch --quiet origin main
if on_github; then
  git fetch --quiet origin "$branch"
fi
if [[ ! -d $worktree ]]; then
  if on_github || git show-ref --quiet --verify "refs/heads/$branch"; then
    git worktree add "$worktree" "$branch" >&2
  else
    git worktree add --no-track -b "$branch" "$worktree" origin/main >&2
  fi
fi

# For clangd. The clang build also has the UI tests. While this build is missing,
# clangd ignores the link and uses build/compile_commands.json.
database=$worktree/compile_commands.json
if [[ ! -e $database && ! -L $database ]]; then
  ln -s build/clang/compile_commands.json "$database"
fi

# The worktree can belong to another clone, so it fetches too.
git -C "$worktree" fetch --quiet origin main
if on_github; then
  git -C "$worktree" pull --quiet --ff-only origin "$branch" >&2
  git -C "$worktree" fetch --quiet origin "$branch"
fi

echo "worktree: $worktree"
echo "pull request: $(gh pr list --head "$branch" --state open --json number --jq '.[0].number // "none"')"
echo "floor: $("$(dirname "$0")/floor.sh" "$worktree")"
echo "not committed: $(git -C "$worktree" status --porcelain | wc -l) files"
echo "commits after main, the oldest first:"
git -C "$worktree" log --reverse origin/main..HEAD \
  --format='%h %s [issue %(trailers:key=Issue,valueonly,separator=%x20)] [done %(trailers:key=Done,valueonly,separator=%x20)]'
