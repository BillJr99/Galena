#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Test the offline web app folder: it has a start page linking every tool, each shipped page flattened to one file
# with no `import` (a browser refuses module imports on a file:// page), and a SHA256SUMS that verifies. Also that
# its own no-network check runs clean on what it built.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SCRIPT="$REPO_ROOT/tools/galena/offline-build.sh"

fail() { echo "FAIL: $*" >&2; exit 1; }

[ -f "$SCRIPT" ] || fail "missing $SCRIPT"

# Hermetic: build into a throwaway tree under the repository, where the test owns every file, rather than a shared
# temporary folder another process could be using. The tree is removed before the test returns either way.
TMP="$REPO_ROOT/build/offline-test"
rm -rf "$TMP"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/tools/galena" "$TMP/tools/ci" "$TMP/shared/channels" "$TMP/shared/backup" "$TMP/shared/radioarea"

# A copy of the tree shape the script expects, with only the inputs it needs: no build output, so a machine that has
# never run make behaves exactly like one that has.
cp "$REPO_ROOT"/tools/galena/offline-build.sh "$TMP/tools/galena/"
cp "$REPO_ROOT"/tools/galena/inline-pages.py "$TMP/tools/galena/"
cp "$REPO_ROOT"/tools/channels.html "$REPO_ROOT"/tools/dm32-backup.html "$REPO_ROOT"/tools/repeaters.html "$TMP/tools/"
for m in channels.mjs backup-manifest.mjs channels-radio.mjs aprs-map.mjs aprs-map-host.mjs; do
  cp "$REPO_ROOT/tools/galena/$m" "$TMP/tools/galena/"
done
cp "$REPO_ROOT"/shared/channels/channels.mjs "$TMP/shared/channels/"
cp "$REPO_ROOT"/shared/backup/manifest.mjs "$TMP/shared/backup/"
cp "$REPO_ROOT"/shared/radioarea/radioarea.mjs "$REPO_ROOT"/shared/radioarea/crc32.mjs "$TMP/shared/radioarea/"
cp "$REPO_ROOT/tools/ci/check_offline_pages.py" "$TMP/tools/ci/"

OUT="$(
  cd "$TMP" && \
  GALENA_VERSION=0.0.1-test \
  bash tools/galena/offline-build.sh 2>&1
)" || fail "offline-build.sh failed: $OUT"
printf '%s\n' "$OUT" | grep -q "load nothing from the network" || fail "the no-network check did not report OK: $OUT"

dir="$TMP/dist/galena-0.0.1-test/web"
for f in index.html channels.html dm32-backup.html repeaters.html; do
  [ -f "$dir/$f" ] || fail "missing $f in the package"
done
[ -f "$dir/SHA256SUMS" ] || fail "missing SHA256SUMS in the package"
(cd "$dir" && sha256sum -c SHA256SUMS >/dev/null) || fail "SHA256SUMS verification failed"

# Every shipped page is one file: no module beside it, and no `import` left in it. This is what makes the folder work
# when it is opened straight off disk, which the source pages in tools/ cannot do.
[ -d "$dir/galena" ] && fail "the package still carries a galena/ module folder beside the pages"
for f in channels.html dm32-backup.html repeaters.html; do
  if grep -qE '^[[:space:]]*import[[:space:]]' "$dir/$f"; then
    fail "$f still has an import statement: it would not run from file://"
  fi
  grep -q '<script type="module">' "$dir/$f" && fail "$f still opens a module script"
done

# The shared rules are MIT and the page wrapper is GPL-3.0-or-later; both notices must travel with every copy, since
# the flattened page is what leaves the repository.
for f in channels.html dm32-backup.html; do
  grep -q 'SPDX-License-Identifier: MIT' "$dir/$f" || fail "$f lost the shared module's MIT notice"
  grep -q 'SPDX-License-Identifier: GPL-3.0-or-later' "$dir/$f" || fail "$f lost its own GPL notice"
done

grep -q 'href="channels.html"' "$dir/index.html" || fail "the start page does not link channels.html"
grep -q 'href="dm32-backup.html"' "$dir/index.html" || fail "the start page does not link dm32-backup.html"
grep -q 'href="repeaters.html"' "$dir/index.html" || fail "the start page does not link repeaters.html"
if grep -q "flasher.html" "$dir/index.html"; then
  fail "the start page links flasher.html but no installer was built"
fi
grep -q "UNTESTED" "$dir/index.html" || fail "the start page lost the untested warning"

echo "PASS: test_offline_build.sh"
