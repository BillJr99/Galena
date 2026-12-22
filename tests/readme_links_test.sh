#!/bin/sh
# Galena README link check: every local screenshot or relative link named in
# README.md must exist in the repo. Prints each missing file, exits nonzero.
# SPDX-License-Identifier: GPL-3.0-or-later
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
README="$ROOT/README.md"
[ -f "$README" ] || { echo "missing README.md"; exit 1; }
links=$(
  { grep -o '!\[[^]]*\]([^)]*)' "$README" | sed 's/^!\[[^]]*\](//; s/)$//';
    grep -o '<img[^>]*src="[^"]*"' "$README" | sed 's/^<img[^>]*src="//; s/"$//';
    grep -o '\[[^]]*\]([^)]*)' "$README" | sed 's/^.*\]//; s/[()]//g'; } | sort -u
)
missing=0
checked=0
missing_list=""
for link in $links; do
  case "$link" in
    ""|"#"*) continue ;;
    http://*|https://*|mailto:*|data:*) continue ;;
  esac
  path=${link%%#*}
  [ -n "$path" ] || continue
  checked=$((checked + 1))
  if [ ! -e "$ROOT/$path" ]; then
    missing_list="$missing_list
missing: $path"
    missing=$((missing + 1))
  fi
done
echo "checked $checked local links, $missing missing"
if [ "$missing" -gt 0 ]; then
  echo "$missing_list"
  exit 1
fi
