#!/usr/bin/env bash
# Companion screenshots, light and dark, from BenchScreenshotTest, for docs/screenshots/companion.
#
# Usage: bash tools/galena/companion-shots.sh
#
# The test runs in the same throwaway JDK 17 container as companion-build.sh; the PNGs it writes are
# copied back and land here. No Gradle runs on the host.
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$repo"
out="docs/screenshots/companion"
mkdir -p "$out"

bill-dockrun --copy "$repo" \
  --env COMPANION_CACHE=/root/.cache/lodestone-companion \
  --env GALENA_SCREENSHOT_DIR=/work/docs/screenshots/companion \
  -- bash tools/galena/companion-build.sh test

run="$(find .dockrun-out -mindepth 1 -maxdepth 1 -type d -print 2>/dev/null | sort | tail -1)"
[ -n "$run" ] || { echo "companion-shots: no .dockrun-out run directory" >&2; exit 1; }
[ -d "$run/docs/screenshots/companion" ] || { echo "companion-shots: the test wrote no screenshots" >&2; exit 1; }
cp -f "$run"/docs/screenshots/companion/*.png "$out/"
echo "wrote $out: $(find "$out" -name '*.png' | wc -l) pictures"
