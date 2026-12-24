#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Test the offline web app folder: it has a start page linking every tool, the shared modules beside the pages that
# import them, and a SHA256SUMS that verifies. Also that its own no-network check runs clean on what it built.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SCRIPT="$REPO_ROOT/tools/galena/offline-build.sh"

fail() { echo "FAIL: $*" >&2; exit 1; }

[ -f "$SCRIPT" ] || fail "missing $SCRIPT"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Hermetic: build into a copy of the repo's page files so the test does not depend on build output being present.
cp "$SCRIPT" "$TMP/offline-build.sh"
chmod +x "$TMP/offline-build.sh"
mkdir -p "$TMP/tools/galena" "$TMP/tools/ci" "$TMP/dist/galena-0.0.1-test"
cp "$REPO_ROOT"/tools/channels.html "$REPO_ROOT"/tools/dm32-backup.html "$REPO_ROOT"/tools/repeaters.html "$TMP/tools/"
cp "$REPO_ROOT"/tools/galena/*.mjs "$TMP/tools/galena/"
cp "$REPO_ROOT/tools/ci/check_offline_pages.py" "$TMP/tools/ci/"

OUT="$(
  cd "$TMP" && \
  GALENA_VERSION=0.0.1-test \
  bash offline-build.sh 2>&1
)" || fail "offline-build.sh failed: $OUT"
printf '%s\n' "$OUT" | grep -q "load nothing from the network" || fail "the no-network check did not report OK: $OUT"

dir="$TMP/dist/galena-0.0.1-test/web"
for f in index.html channels.html dm32-backup.html repeaters.html galena/channels.mjs; do
  [ -f "$dir/$f" ] || fail "missing $f in the package"
done
[ -f "$dir/SHA256SUMS" ] || fail "missing SHA256SUMS in the package"
(cd "$dir" && sha256sum -c SHA256SUMS >/dev/null) || fail "SHA256SUMS verification failed"

grep -q 'href="channels.html"' "$dir/index.html" || fail "the start page does not link channels.html"
grep -q 'href="dm32-backup.html"' "$dir/index.html" || fail "the start page does not link dm32-backup.html"
grep -q 'href="repeaters.html"' "$dir/index.html" || fail "the start page does not link repeaters.html"
if grep -q "flasher.html" "$dir/index.html"; then
  fail "the start page links flasher.html but no installer was built"
fi
grep -q "UNTESTED" "$dir/index.html" || fail "the start page lost the untested warning"

echo "PASS: test_offline_build.sh"
