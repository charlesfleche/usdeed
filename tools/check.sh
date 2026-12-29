#!/usr/bin/env bash
# Run all the checks, in parallel. When they pass, record the tested commit.
# With the argument `static`, run only clang-tidy and cppcheck, and record
# nothing.

# To add a check: write a check_<name> function, and add <name> to the list.
checks=(gcc clang asan format tidy cppcheck)
mode=${1-}
case $mode in
'') ;;
static) checks=(tidy cppcheck) ;;
*)
  echo "usage: check.sh [static]" >&2
  exit 2
  ;;
esac

set -o pipefail

build() { cmake --build "build/$1" -j "$(nproc)"; }

# Arguments: the build folder, then more options of ctest.
run_tests() {
  ctest --test-dir "build/$1" -j "$(nproc)" --output-on-failure --no-tests=error \
    "${@:2}"
}

# `-C valgrind` adds the runs in valgrind to the tests. The "possibly lost"
# blocks do not fail a test: the notes show them after a pass.
check_gcc() {
  cmake -S . --preset gcc && build gcc && run_tests gcc -C valgrind &&
    awk '/ are possibly lost in /{p=1} p; /^==[0-9]+== $/{p=0}' \
      build/gcc/Testing/Temporary/LastTest.log >"$logs/gcc.notes"
}

# Print the coverage of each file of usdeed by the tests of the clang build, and
# the lines that no test runs. Fail if there is one.
coverage() {
  local llvm objects program lcov missing profiles=build/clang/profiles
  # The llvm-cov of the same LLVM install as the compiler.
  llvm=$(dirname "$(readlink -f "$(command -v clang++)")")
  "$llvm/llvm-profdata" merge -o "$profiles/all.profdata" \
    "$profiles"/*.profraw || return 1
  # A new library goes here. The test programs too: some templates of the
  # headers have an instance only there.
  objects=(build/clang/usdeed/bin/usdeed
    -object build/clang/usdeed/base/libusdeed_base.so
    -object build/clang/usdeed/core/usdeedCore.so)
  while read -r program; do
    objects+=(-object "$program")
  done < <(find build/clang/usdeed/{base,core} -maxdepth 1 -type f -executable \
    ! -name '*.so')
  # The sources: without the tests, extern, and usdeed/scratch.
  local args=("${objects[@]}" -instr-profile="$profiles/all.profdata"
    -ignore-filename-regex='/testenv/' usdeed/base usdeed/core usdeed/bin)
  "$llvm/llvm-cov" report "${args[@]}" -show-branch-summary=false \
    -show-region-summary=false >"$logs/clang.notes" || return 1
  lcov=$("$llvm/llvm-cov" export -format=lcov "${args[@]}") || return 1
  # SF: a file. DA: a line of it, and its count.
  if ! grep -q '^DA:' <<<"$lcov"; then
    echo "check.sh: llvm-cov gave no lines to measure."
    return 1
  fi
  missing=$(awk -F'[:,]' -v root="$PWD/" '
    /^SF:/ { file = $2; sub(root, "", file) }
    /^DA:/ && $3 == 0 { print file ":" $2 }' <<<"$lcov") || return 1
  [[ -z $missing ]] && return
  cat "$logs/clang.notes"
  echo "check.sh: the coverage is below 100%. No test runs these lines:"
  echo "$missing"
  return 1
}

# Configured before the checks start: tidy and cppcheck read this folder too.
# %p: each process writes its own profile.
check_clang() {
  build clang && rm -rf build/clang/profiles &&
    LLVM_PROFILE_FILE="$PWD/build/clang/profiles/%p.profraw" run_tests clang &&
    coverage
}

# 30 s of new inputs for the fuzzer of CommandStack, in one process, so that the
# tests keep their cores. The first folder gets the new inputs, and keeps them
# for the next run.
fuzz() {
  local dir=build/asan/fuzz
  mkdir -p "$dir/corpus" &&
    LSAN_OPTIONS="suppressions='$PWD/tools/lsan.supp'" \
      build/asan/usdeed/base/fuzzCommandStack -max_total_time=30 -max_len=256 \
      -timeout=10 -artifact_prefix="$PWD/$dir/" \
      "$dir/corpus" usdeed/base/testenv/fuzzCommandStack.inputs
}

# The fuzzer runs at the same time as the tests, after the one build.
check_asan() {
  local pid status=0
  cmake -S . --preset asan && build asan || return 1
  fuzz >"$logs/fuzz" 2>&1 &
  pid=$!
  run_tests asan || status=1
  if ! wait "$pid"; then
    cat "$logs/fuzz"
    echo "check.sh: the fuzzer failed. The line 'Test unit written to' above" \
      "gives the input. To save it, see \"Fuzzing\" in CLAUDE.md."
    status=1
  fi
  return "$status"
}

# The C++ files that the format check and clang-tidy check.
sources=('*.h' '*.cpp' ':!usdeed/scratch')

check_format() {
  git ls-files -z -- "${sources[@]}" |
    xargs -0 -r clang-format --dry-run --Werror
}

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

# A compilation database for the headers given in $1, one on each line: CMake
# has none. Each one gets the command of a .cpp of usdeed/core, which has the
# include folders of all the libraries.
header_commands() {
  local command header sep='['
  command=$(sed -n "s|^ *\"command\": \"\(.*\) -o [^ ]* -c $PWD/usdeed/core/[^ ]*\",\$|\1|p" \
    build/clang/compile_commands.json | head -n 1)
  [[ -n $command ]] || return 1
  while read -r header; do
    printf '%s{"directory": "%s", "file": "%s",\n "command": "%s -x c++ -o %s.o -c %s"}' \
      "$sep" "$PWD" "$PWD/$header" "$command" "$header" "$PWD/$header"
    sep=,
  done <<<"$1"
  echo ']'
}

# The files that the change affects: the changed ones, and those that include a
# changed header, directly or not. All of them if there is no base, or if the
# change is about how the files are checked or compiled. A .cpp that is not in
# the CMake build is affected only when it changes itself.
affected_files() {
  local base changed all scan deps headers file
  # quotePath: else git quotes a name that is not ASCII, and it is skipped.
  local git=(git -c core.quotePath=false)
  all=$("${git[@]}" ls-files --cached --others --exclude-standard -- "${sources[@]}") ||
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
  scan=$(dirname "$(readlink -f "$(command -v clang-tidy)")")/clang-scan-deps
  header_commands "$(grep '\.h$' <<<"$all")" >"$logs/headers.json" || return 1
  # One line for each .cpp of the build, and for each header: the object, the
  # file, all its headers.
  deps=$(for db in build/clang/compile_commands.json "$logs/headers.json"; do
    "$scan" -compilation-database "$db" || exit 1
  done | sed -e ':a;/\\$/{N;s/\\\n//;ba}') || return 1
  headers=$(grep '\.h$' <<<"$changed" | sed "s|^|$PWD/|")
  [[ -z $headers ]] ||
    changed+=$'\n'$(grep -F "$headers" <<<"$deps" | awk '{print $2}' | sed "s|^$PWD/||")

  while read -r file; do
    if [[ -f $file ]] && grep -qxF -- "$file" <<<"$changed"; then
      echo "$file"
    fi
  done <<<"$all"
}

# clang-tidy runs on each header too: misc-include-cleaner checks only the
# includes of the file that it runs on.
check_tidy() {
  local files
  files=$(affected_files) || return 1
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
    --file-filter="$PWD/usdeed/core/*" \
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
# `static` keeps it: its commit passed all the checks.
[[ $mode == static ]] || rm -f "$stamp"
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
    [[ ! -s $logs/$check.notes ]] || cat "$logs/$check.notes"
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
[[ $mode != static ]] || exit 0

if [[ -n $commit && $commit == "$(clean_head)" ]]; then
  echo "$commit" >"$stamp"
  echo "$commit" >"$last_passed"
  echo "check.sh: all checks passed for $commit"
else
  echo "check.sh: all checks passed. Changes are not committed, so no commit is recorded."
fi
