#!/usr/bin/env bash
# Compare the symbols that a library exports with the permitted list.
# usage: check_symbols.sh [--update] <library> <list>

set -o pipefail

update=
if [[ $1 == --update ]]; then
  update=1
  shift
fi
library=$1 list=$2

# The demangled names, without the address and the type of nm, and without the
# version of OpenUSD in its namespace.
symbols() {
  nm -D --defined-only -C "$library" |
    sed -e 's/^[0-9a-f]* *[A-Za-z] //' -e 's/pxrInternal_v[^:]*::/pxr::/g' |
    LC_ALL=C sort -u
}

if [[ $update ]]; then
  symbols >"$list"
elif ! symbols | diff -u --label "$list" --label "$library" "$list" -; then
  echo "The exported symbols changed: + is new, - is gone. If this is"
  echo "intended, run: $0 --update $library $list"
  exit 1
fi
