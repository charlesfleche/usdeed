#!/usr/bin/env bash
# Run all the checks, in parallel. When they pass, record the tested commit.
# With the argument `static`, run only clang-tidy and cppcheck, and do not
# record the commit.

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

# A compilation database for the headers given in $1, one on each line: CMake
# has none. Each one gets the command of a .cpp of usdeed/core, which has the
# include folders of all the libraries.
header_commands() {
  local command header sep='['
  command=$(sed -n "s|^ *\"command\": \"\(.*\) -o [^ ]* -c $PWD/usdeed/core/[^ ]*\",\$|\1|p" \
    build/clang/compile_commands.json | head -n 1)
  [[ -n $command ]] || return 1
  while read -r header; do
    printf '%s{\n"directory": "%s",\n"command": "%s -x c++ -o %s.o -c %s",\n"file": "%s"\n}\n' \
      "$sep" "$PWD" "$command" "$header" "$PWD/$header" "$PWD/$header"
    sep=,
  done <<<"$1"
  echo ']'
}

# Newer than the compiler: from LLVM 22, clang-tidy does not analyze the code of
# the system headers (OpenUSD, ImGui), and is much faster.
clang_tidy=clang-tidy-22

# Write what the keys of tidy_key are made of in $logs, for the files of $1:
# `common` for all the files, `commands` and `deps` with the compile command and
# the included files of each one.
tidy_inputs() {
  local tidy db
  tidy=$(command -v "$clang_tidy") || {
    echo "check.sh: $clang_tidy is not installed. Install the packages" \
      "clang-tidy-22 and clang-tools-22."
    return 1
  }
  tidy=$(readlink -f "$tidy") || return 1
  # This script has the options of clang-tidy, so it is an input too.
  { sha256sum .clang-tidy tools/check.sh "$tidy" && "$tidy" --version; } \
    >"$logs/common" || return 1
  header_commands "$(grep '\.h$' <<<"$1")" >"$logs/headers.json" || return 1
  local databases=(build/clang/compile_commands.json "$logs/headers.json")
  # One line for each command: the file, then the folder and the command.
  awk '/^ *"directory":/ { directory = $0 } /^ *"command":/ { command = $0 }
    /^ *"file":/ { gsub(/^ *"file": "|",?$/, "")
      print $0 "\t" directory command }' "${databases[@]}" >"$logs/commands" ||
    return 1
  # One line for each command: the object, the file, all the files that it
  # includes. The clang-scan-deps of the same LLVM install as clang-tidy.
  for db in "${databases[@]}"; do
    "$(dirname "$tidy")/clang-scan-deps" -compilation-database "$db" || exit 1
  done | sed -e ':a;/\\$/{N;s/\\\n//;ba}' >"$logs/deps"
}

# The hash of all that clang-tidy reads to check the file $1: the same hash
# means the same result. The path of the worktree is not part of it, so all the
# worktrees get the same one. Fail if an input is unknown.
tidy_key() {
  local commands deps sums
  commands=$(awk -F'\t' -v file="$PWD/$1" '$1 == file' "$logs/commands")
  mapfile -t deps < <(awk -v file="$PWD/$1" \
    '$2 == file { for (i = 2; i <= NF; i++) print $i }' "$logs/deps")
  [[ -n $commands ]] && ((${#deps[@]})) || return 1
  sums=$(sha256sum -- "${deps[@]}") || return 1
  printf '%s\n' "$1" "$(<"$logs/common")" "$commands" "$sums" |
    sed "s|$PWD|@|g" | sha256sum | cut -d ' ' -f 1
}

# Run clang-tidy on the file $1, unless it passed before with the same inputs.
tidy_file() {
  local key status=0
  key=$(tidy_key "$1") && [[ -e $cache/passed/$key ]] && return 0
  echo "$1"
  SECONDS=0
  "$clang_tidy" -p build/clang --quiet "$1" || status=$?
  echo "$SECONDS" >"$cache/seconds/${1//\//%}"
  # Only the files of this run: the main loop prints them.
  printf '%5d s  %s\n' "$SECONDS" "$1" >>"$logs/tidy.times"
  # The key again: a file that changed during the run did not pass.
  if ((status == 0)) && [[ -n $key && $key == "$(tidy_key "$1")" ]]; then
    : >"$cache/passed/$key"
  fi
  return "$status"
}

# The files of $1, the slowest first, so that none runs alone at the end: by the
# time of their last run, and the new ones before, the largest first.
slowest_first() {
  local file seconds
  while read -r file; do
    seconds=$(cat "$cache/seconds/${file//\//%}" 2>/dev/null)
    printf '%s\t%s\t%s\n' "${seconds:-999999}" "$(stat -c %s "$file")" "$file"
  done <<<"$1" | sort -k 1,1nr -k 2,2nr | cut -f 3
}

# clang-tidy runs on each header too: misc-include-cleaner checks only the
# includes of the file that it runs on.
check_tidy() {
  local all files file
  # quotePath: else git quotes a name that is not ASCII, and it is skipped.
  all=$(git -c core.quotePath=false ls-files --cached --others \
    --exclude-standard -- "${sources[@]}") || return 1
  # Without the deleted files.
  files=$(while read -r file; do
    [[ ! -f $file ]] || echo "$file"
  done <<<"$all")
  [[ -n $files ]] || return 0
  # In the git folder: all the worktrees of the clone share it.
  # shortcut: nothing removes the old entries, which are empty files. Delete
  # the folder if it gets large.
  cache=$(git rev-parse --git-common-dir)/tidy-cache || return 1
  mkdir -p "$cache/passed" "$cache/seconds" && tidy_inputs "$files" || return 1
  export logs cache clang_tidy
  export -f tidy_key tidy_file
  slowest_first "$files" |
    xargs -d '\n' -n 1 -P "$(nproc)" bash -c 'tidy_file "$1"' tidy_file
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
commit=$(clean_head)

logs=$(mktemp -d) || exit 1
trap 'rm -rf "$logs"' EXIT

if ! cmake -S . --preset clang >"$logs/configure" 2>&1; then
  cat "$logs/configure"
  echo "check.sh: failed checks: clang (configure)" >&2
  exit 1
fi

# Run the check $1, and write its duration in $logs.
timed() {
  local status=0
  SECONDS=0
  "check_$1" || status=$?
  echo "$SECONDS" >"$logs/$1.seconds"
  return "$status"
}

pids=()
for check in "${checks[@]}"; do
  timed "$check" >"$logs/$check" 2>&1 &
  pids+=($!)
done

failed=()
for i in "${!checks[@]}"; do
  check=${checks[i]}
  if wait "${pids[i]}"; then
    echo "check.sh: $check passed in $(<"$logs/$check.seconds") s"
    [[ ! -s $logs/$check.notes ]] || cat "$logs/$check.notes"
  else
    echo "check.sh: $check FAILED in $(<"$logs/$check.seconds") s. Its output:"
    cat "$logs/$check"
    failed+=("$check")
  fi
  # The duration of each file of clang-tidy, the slowest first.
  if [[ $check == tidy && -s $logs/tidy.times ]]; then
    echo "check.sh: duration of each file of tidy:"
    sort -k 1,1nr "$logs/tidy.times"
  fi
done

if ((${#failed[@]})); then
  echo "check.sh: failed checks: ${failed[*]}" >&2
  exit 1
fi
[[ $mode != static ]] || exit 0

if [[ -n $commit && $commit == "$(clean_head)" ]]; then
  echo "$commit" >"$stamp"
  echo "check.sh: all checks passed for $commit"
else
  echo "check.sh: all checks passed. Changes are not committed, so no commit is recorded."
fi
