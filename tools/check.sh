#!/usr/bin/env bash
# Run all the checks, in parallel. When they pass, record the tested commit.

# To add a check: write a check_<name> function, and add <name> to the list.
checks=(gcc clang format)

set -o pipefail

build() {
  cmake -S . --preset "$1" && cmake --build "build/$1" -j "$(nproc)"
}

check_gcc() { build gcc; }

check_clang() { build clang; }

check_format() {
  git ls-files -z -- '*.h' '*.cpp' ':!usdeed/scratch' |
    xargs -0 -r clang-format --dry-run --Werror
}

# The commit of HEAD, or nothing if a change is not committed.
clean_head() {
  local status
  status=$(git status --porcelain --untracked-files=normal) &&
    [[ -z $status ]] && git rev-parse HEAD
}

cd -- "$(dirname -- "$0")/.." || exit 1

export USD_ROOT="${USD_ROOT:-$(ls -d "$HOME"/opt/OpenUSD-v*/ 2>/dev/null | sort -V | tail -1)}"
if [[ -z $USD_ROOT ]]; then
  echo "check.sh: no OpenUSD install in ~/opt. Set USD_ROOT." >&2
  exit 1
fi

mkdir -p build || exit 1
# Two runs at the same time would break the build folders.
exec 9>build/check.lock
flock 9 || exit 1

stamp=build/checked-commit
rm -f "$stamp"
commit=$(clean_head)

logs=$(mktemp -d) || exit 1
trap 'rm -rf "$logs"' EXIT

pids=()
for check in "${checks[@]}"; do
  "check_$check" >"$logs/$check" 2>&1 &
  pids+=($!)
done

failed=()
for i in "${!checks[@]}"; do
  check=${checks[i]}
  if wait "${pids[i]}"; then
    echo "check.sh: $check passed"
  else
    echo "check.sh: $check FAILED. Its output:"
    cat "$logs/$check"
    failed+=("$check")
  fi
done

if ((${#failed[@]})); then
  echo "check.sh: failed checks: ${failed[*]}" >&2
  exit 1
fi

if [[ -n $commit && $commit == "$(clean_head)" ]]; then
  echo "$commit" >"$stamp"
  echo "check.sh: all checks passed for $commit"
else
  echo "check.sh: all checks passed. Changes are not committed, so no commit is recorded."
fi
