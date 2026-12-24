#!/usr/bin/env bash
# Help to write the local commits again, for the review of the user.
#
# Usage: reorganize.sh start <worktree>
#          Save the work as refs/worktree/reviewed, and put all the changes after the
#          floor back in the worktree, not committed.
#        reorganize.sh check <worktree>
#          Check that the new commits have the same code as the work that the
#          reviewers saw, that each one builds, and that each one names its issue.
set -euo pipefail

if (($# != 2)) || [[ $1 != start && $1 != check ]]; then
  echo "usage: reorganize.sh start|check <worktree>" >&2
  exit 2
fi
worktree=$2
g() { git -C "$worktree" "$@"; }
floor=$("$(dirname "$0")/floor.sh" "$worktree")

if [[ -n $(g status --porcelain) ]]; then
  echo "reorganize.sh: changes are not committed" >&2
  exit 1
fi

if [[ $1 == start ]]; then
  # Each worktree has its own refs/worktree/.
  g update-ref refs/worktree/reviewed HEAD
  g log --reverse --format='%h %s' "$floor..HEAD"
  # --intent-to-add: "git diff" then shows the new files too.
  g reset --quiet --mixed --intent-to-add "$floor"
  echo "To get the old commits back: git -C $worktree reset --hard refs/worktree/reviewed"
  exit
fi

if ! g diff --quiet refs/worktree/reviewed HEAD; then
  echo "reorganize.sh: the code is not the code that was reviewed:" >&2
  g diff --stat refs/worktree/reviewed HEAD >&2
  exit 1
fi
for commit in $(g rev-list --reverse "$floor..HEAD"); do
  if [[ -z $(g log -1 --format='%(trailers:key=Issue,valueonly)' "$commit") ]]; then
    echo "reorganize.sh: no \"Issue: #<number>\" line: $(g log -1 --oneline "$commit")" >&2
    exit 1
  fi
done
if [[ -n $(g diff --name-only "$floor" HEAD -- '*.h' '*.cpp' '*.txt' '*.cmake' '*.in' '*.json') ]]; then
  branch=$(g symbolic-ref --short HEAD)
  trap 'g checkout --quiet "$branch"' EXIT
  for commit in $(g rev-list --reverse "$floor..HEAD"); do
    g checkout --quiet --detach "$commit"
    if ! output=$(cmake --build "$worktree/build" -j"$(nproc)" 2>&1); then
      tail -40 <<<"$output" >&2
      echo "reorganize.sh: does not build: $(g log -1 --oneline "$commit")" >&2
      exit 1
    fi
  done
fi
echo "ok"
