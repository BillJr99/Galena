#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Every `*.test.mjs` under shared/ and web/, with Node's own test runner. No packages, no network. A tree with no
# tests yet is not an error, so the globs that match nothing are dropped rather than passed to Node.
set -euo pipefail
# ** must mean "any depth": without globstar bash treats it as one level, so a test two
# directories down would never run.
shopt -s globstar nullglob
cd "$(dirname "$0")/../.."
files=()
for tree in shared web; do
  for f in "$tree"/*.test.mjs "$tree"/**/*.test.mjs; do
    [ -f "$f" ] && files+=("$f")
  done
done
if [ "${#files[@]}" -eq 0 ]; then
  echo "[shared-tests] no tests yet"
  exit 0
fi
exec node --test "${files[@]}"
