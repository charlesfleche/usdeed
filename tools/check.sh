#!/usr/bin/env bash
# Run all the checks, in parallel. When they pass, record the tested commit.

# To add a check: write a check_<name> function, and add <name> to the list.
checks=(gcc clang format tidy cppcheck)

set -o pipefail

build() { cmake --build "build/$1" -j "$(nproc)"; }

check_gcc() { cmake -S . --preset gcc && build gcc; }

# Configured before the checks start: tidy and cppcheck read this folder too.
check_clang() { build clang; }

check_format() {
  git ls-files -z -- '*.h' '*.cpp' ':!usdeed/scratch' |
    xargs -0 -r clang-format --dry-run --Werror
}

# The .cpp files of the folders that clang-tidy checks. #121 adds core.
tidy_sources=('usdeed/base/*.cpp' 'usdeed/bin/*.cpp')

# The commit that the change starts from: the last one that passed all the
# checks in this build folder, else the merge base with origin/main.
change_base() {
  local last
  last=$(cat "$last_passed" 2>/dev/null)
  if [[ -n $last ]] && git merge-base --is-ancestor "$last" HEAD 2>/dev/null; then
    echo "$last"
  else
    git merge-base origin/main HEAD
  fi
}

# The .cpp files that the change affects: the changed ones, and those that
# include a changed header, directly or not. All of them if there is no base,
# or if the change is about how the files are checked or compiled. A .cpp that
# is not in the CMake build is affected only when it changes itself.
affected_sources() {
  local base changed all tidy scan deps root includers file
  # quotePath: else git quotes a name that is not ASCII, and it is skipped.
  local git=(git -c core.quotePath=false)
  all=$("${git[@]}" ls-files --cached --others --exclude-standard -- "${tidy_sources[@]}") ||
    return 1
  if base=$(change_base); then
    changed=$("${git[@]}" diff --name-only --no-renames "$base" &&
      "${git[@]}" ls-files --others --exclude-standard) || return 1
  fi
  if [[ -z $base ]] ||
    grep -qxE '\.clang-tidy|tools/check\.sh|CMakePresets\.json|(.*/)?CMakeLists\.txt' <<<"$changed"; then
    changed=$all
  fi

  # The clang-scan-deps of the same LLVM install as clang-tidy.
  tidy=$(command -v clang-tidy) && tidy=$(readlink -f "$tidy")
  scan=${tidy%/*}/clang-scan-deps
  if [[ ! -x $scan ]]; then
    echo "check.sh: no clang-scan-deps next to clang-tidy. Install clang-tools." >&2
    return 1
  fi
  # One make rule for each .cpp of the build: the .cpp, then all its headers.
  deps=$("$scan" -compilation-database build/clang/compile_commands.json) ||
    return 1
  # Make the project paths relative, as git prints them.
  root=${PWD// /\\ }/
  deps=${deps//"$root"/}
  includers=$(CHANGED=$changed awk '
    BEGIN { n = split(ENVIRON["CHANGED"], c, "\n"); for (i = 1; i <= n; i++) if (c[i] ~ /\.h$/) header[c[i]] }
    /^[^ ]/ { main = "" }
    {
      for (i = 1; i <= NF; i++) {
        if ($i == "\\" || $i ~ /:$/) continue
        if (main == "") main = $i
        if ($i in header) print main
      }
    }' <<<"$deps") || return 1
  changed+=$'\n'$includers

  while read -r file; do
    if [[ -f $file ]] && grep -qxF -- "$file" <<<"$changed"; then
      echo "$file"
    fi
  done <<<"$all"
}

check_tidy() {
  local files
  files=$(affected_sources) || return 1
  [[ -n $files ]] || return 0
  echo "$files"
  # --config-file: see .clang-tidy.
  xargs -d '\n' -n 1 -P "$(nproc)" \
    clang-tidy -p build/clang --config-file=.clang-tidy --quiet <<<"$files"
}

# No unusedFunction: the users of base are not checked. cppcheck does not read
# the OpenUSD headers, so it must get their namespace macros.
check_cppcheck() {
  cppcheck --project="$PWD/build/clang/compile_commands.json" \
    --file-filter="$PWD/usdeed/base/*" --file-filter="$PWD/usdeed/bin/*" \
    --enable=warning,style,performance,portability \
    --inline-suppr --error-exitcode=1 --quiet -j "$(nproc)" \
    -DPXR_NAMESPACE_OPEN_SCOPE= -DPXR_NAMESPACE_CLOSE_SCOPE= \
    -DPXR_NAMESPACE_USING_DIRECTIVE=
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
# Stays after a failed run: only change_base reads it, never the hook.
last_passed=build/last-passed-commit
commit=$(clean_head)

logs=$(mktemp -d) || exit 1
trap 'rm -rf "$logs"' EXIT

if ! cmake -S . --preset clang >"$logs/configure" 2>&1; then
  cat "$logs/configure"
  echo "check.sh: failed checks: clang (configure)" >&2
  exit 1
fi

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
  echo "$commit" >"$last_passed"
  echo "check.sh: all checks passed for $commit"
else
  echo "check.sh: all checks passed. Changes are not committed, so no commit is recorded."
fi
