#!/usr/bin/env bash
# Print the floor of a worktree: the last commit that must not change any more.
# The commits after it are only local. It is the last commit on GitHub, or the
# merge of main that is on top of it.
#
# Usage: floor.sh <worktree>
set -euo pipefail

worktree=${1:?usage: floor.sh <worktree>}
g() { git -C "$worktree" "$@"; }

branch=$(g symbolic-ref --short HEAD)
pushed=$(g rev-parse --quiet --verify "refs/remotes/origin/$branch" || true)
if [[ -z $pushed ]] || g merge-base --is-ancestor "$pushed" origin/main; then
  # No commit of this work is on GitHub.
  g merge-base origin/main HEAD
  exit
fi
if ! g merge-base --is-ancestor "$pushed" HEAD; then
  echo "floor.sh: $branch does not have the last commit on GitHub: $pushed" >&2
  exit 1
fi
merge=$(g rev-list --first-parent --merges -1 "$pushed..HEAD")
echo "${merge:-$pushed}"
