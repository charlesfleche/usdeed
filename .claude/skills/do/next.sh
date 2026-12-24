#!/usr/bin/env bash
# Continue a Feature or the batch of Bugs in a new session: the context of a
# session grows with each issue, and each step reads all of it again.
#
# Usage: next.sh <feature>|bugs
set -euo pipefail

if [[ ! ${1-} =~ ^([0-9]+|bugs)$ ]]; then
  echo "usage: next.sh <feature>|bugs" >&2
  exit 2
fi
if [[ ${USDEED_BACKGROUND-} == 1 ]]; then
  # An entry of the queue of tools/githubhooks/run.py. It is the newest one, so
  # the approvals that wait are merged first.
  touch "${USDEED_HOOK_QUEUE:?}/$1"
  echo "queued $1"
else
  echo "To continue, start a new session with: /do $1"
fi
