#!/usr/bin/env bash
# Test that tools/galena/release-build.sh fails closed when signing is required
# and no signing key is available, and skips the APK cleanly when flasher/ is absent.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SCRIPT="$REPO_ROOT/tools/galena/release-build.sh"

fail() { echo "FAIL: $*" >&2; exit 1; }

[ -f "$SCRIPT" ] || fail "missing $SCRIPT"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Hermetic: release-build.sh also looks under $HOME for the owner's signing folder, so a host that
# holds the real one would take the signed branch. Point HOME at an empty folder for the whole run.
export HOME="$TMP/home"
mkdir -p "$HOME"

# 1. Fail closed when flasher/ exists and GALENA_REQUIRE_SIGNED=1 with no signing key.
FAKE_REPO="$TMP/repo-signed-required"
mkdir -p "$FAKE_REPO/tools/galena" "$FAKE_REPO/flasher" "$FAKE_REPO/build"
cp "$SCRIPT" "$FAKE_REPO/tools/galena/release-build.sh"
chmod +x "$FAKE_REPO/tools/galena/release-build.sh"
# release-build.sh calls the offline package builder, so a fixture without it fails with 127 instead of testing
# what it was written to test.
copy_offline_inputs() {
  cp "$REPO_ROOT/tools/galena/offline-build.sh" "$REPO_ROOT/tools/galena/inline-pages.py" "$1/tools/galena/"
  # The pages, the wrapper modules they import, the shared rules those reach, and the no-network checker.
  cp "$REPO_ROOT"/tools/channels.html "$REPO_ROOT"/tools/dm32-backup.html "$REPO_ROOT"/tools/repeaters.html "$1/tools/"
  for m in channels.mjs backup-manifest.mjs channels-radio.mjs aprs-map.mjs aprs-map-host.mjs; do
    cp "$REPO_ROOT/tools/galena/$m" "$1/tools/galena/"
  done
  mkdir -p "$1/shared/channels" "$1/shared/backup" "$1/shared/radioarea" "$1/tools/ci"
  cp "$REPO_ROOT/shared/channels/channels.mjs" "$1/shared/channels/"
  cp "$REPO_ROOT/shared/backup/manifest.mjs" "$1/shared/backup/"
  cp "$REPO_ROOT"/shared/radioarea/*.mjs "$1/shared/radioarea/"
  cp "$REPO_ROOT/tools/ci/check_offline_pages.py" "$1/tools/ci/"
}
copy_offline_inputs "$FAKE_REPO"
printf 'fake-raw' > "$FAKE_REPO/build/wavex-dm32.bin"
printf 'fake-bf' > "$FAKE_REPO/build/wavex-dm32-baofeng.bin"

EMPTY_SIGNING="$TMP/empty-signing"
mkdir -p "$EMPTY_SIGNING"

set +e
OUT="$(
  cd "$FAKE_REPO" && \
  GALENA_REQUIRE_SIGNED=1 \
  GALENA_SKIP_FIRMWARE=1 \
  GALENA_SIGNING_DIR="$EMPTY_SIGNING" \
  GALENA_SIGNING_MOUNT="$TMP/no-mount" \
  GALENA_VERSION="0.0.1-test" \
  bash tools/galena/release-build.sh 2>&1
)"
RC=$?
set -e

[ "$RC" -ne 0 ] || fail "expected non-zero exit when signing key is missing (got 0): $OUT"
printf '%s\n' "$OUT" | grep -qiE "unsigned|signing" || fail "expected unsigned/signing error message, got: $OUT"
if find "$FAKE_REPO/dist" -name '*.apk' 2>/dev/null | grep -q .; then
  fail "unsigned APK must not be produced when GALENA_REQUIRE_SIGNED=1"
fi

# 2. Skip APK cleanly with a clear message when flasher/ is absent.
FAKE_NO_FLASHER="$TMP/repo-no-flasher"
mkdir -p "$FAKE_NO_FLASHER/tools/galena" "$FAKE_NO_FLASHER/build"
cp "$SCRIPT" "$FAKE_NO_FLASHER/tools/galena/release-build.sh"
chmod +x "$FAKE_NO_FLASHER/tools/galena/release-build.sh"
copy_offline_inputs "$FAKE_NO_FLASHER"
printf 'fake-raw' > "$FAKE_NO_FLASHER/build/wavex-dm32.bin"
printf 'fake-bf' > "$FAKE_NO_FLASHER/build/wavex-dm32-baofeng.bin"

OUT2="$(
  cd "$FAKE_NO_FLASHER" && \
  GALENA_REQUIRE_SIGNED=1 \
  GALENA_SKIP_FIRMWARE=1 \
  GALENA_SIGNING_DIR="$EMPTY_SIGNING" \
  GALENA_SIGNING_MOUNT="$TMP/no-mount" \
  GALENA_VERSION="0.0.1-test" \
  bash tools/galena/release-build.sh 2>&1
)"
printf '%s\n' "$OUT2" | grep -qi "flasher/" || fail "expected clear skip message mentioning flasher/, got: $OUT2"
[ -f "$FAKE_NO_FLASHER/dist/galena-0.0.1-test/SHA256SUMS" ] || fail "missing SHA256SUMS in dist"
[ -f "$FAKE_NO_FLASHER/dist/galena-0.0.1-test/galena-0.0.1-test-dm32.bin" ] || fail "missing versioned raw firmware"
[ -f "$FAKE_NO_FLASHER/dist/galena-0.0.1-test/galena-0.0.1-test-dm32-baofeng.bin" ] || fail "missing versioned baofeng firmware"
(cd "$FAKE_NO_FLASHER/dist/galena-0.0.1-test" && sha256sum -c SHA256SUMS >/dev/null) || fail "SHA256SUMS verification failed"

echo "PASS: test_release_unsigned_failclosed.sh"
