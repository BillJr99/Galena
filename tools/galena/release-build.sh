#!/usr/bin/env bash
# Build a Galena release bundle under dist/galena-<version>/:
#   galena-<version>-dm32.bin            raw DM-32 firmware image
#   galena-<version>-dm32-baofeng.bin    Baofeng BFUV32-V2 framed firmware image
#   galena-<version>-installer.html      standalone WebSerial installer (when built)
#   GalenaFlasher-<version>.apk          signed Android flasher APK (when flasher/ exists)
#   BUILD-INFO.txt, SHA256SUMS
#
# Signing fails closed by default (GALENA_REQUIRE_SIGNED=1) when flasher/ is
# present: missing key material exits non-zero rather than producing an unsigned
# APK. Pass GALENA_REQUIRE_SIGNED=0 explicitly for an unsigned local test build.
set -euo pipefail

cd "$(dirname "$0")/../.."

skip_firmware="${GALENA_SKIP_FIRMWARE:-0}"
require_signed="${GALENA_REQUIRE_SIGNED:-1}"
version="${GALENA_VERSION:-}"

for arg in "$@"; do
  case "$arg" in
    --skip-firmware) skip_firmware=1 ;;
    --require-signed) require_signed=1 ;;
    --version=*) version="${arg#--version=}" ;;
    -h|--help)
      sed -n '2,12p' "$0"
      exit 0
      ;;
    *)
      echo "release-build: unknown option: $arg" >&2
      exit 2
      ;;
  esac
done

if [ -z "$version" ]; then
  if [ -n "${GITHUB_REF_NAME:-}" ] && [[ "${GITHUB_REF_NAME}" == v* ]]; then
    version="${GITHUB_REF_NAME#v}"
  elif git describe --tags --exact-match >/dev/null 2>&1; then
    version="$(git describe --tags --exact-match)"
    version="${version#v}"
  else
    version="0.0.0-dev"
  fi
fi

find_signing_dir() {
  local d
  local candidates=()
  [ -n "${GALENA_SIGNING_DIR:-}" ] && candidates+=("$GALENA_SIGNING_DIR")
  [ -n "${GALENA_SIGNING_MOUNT:-}" ] && candidates+=("$GALENA_SIGNING_MOUNT")
  candidates+=("$HOME/Documents/galena-signing" "/signing" "local-signing" "keystore")
  for d in "${candidates[@]}"; do
    if [ -f "$d/galena-flasher.jks" ] && [ -f "$d/signing.properties" ]; then
      printf '%s\n' "$d"
      return 0
    fi
  done
  return 1
}

signing_dir=""
if [ -d flasher ]; then
  if signing_dir="$(find_signing_dir)"; then
    :
  elif [ "$require_signed" = "1" ]; then
    echo "release-build: GALENA_REQUIRE_SIGNED=1 and flasher/ is present, but no signing key was found; refusing to build an unsigned release." >&2
    exit 2
  fi
fi

out="dist/galena-$version"
rm -rf "$out"
mkdir -p "$out"

# A release never contains the AMBE voice code, even where a local voice folder exists.
export VOICE_DIR=

if [ "$skip_firmware" != "1" ]; then
  make all
  if [ -f tools/make_flasher.py ] && [ -f tools/flasher-template.html ] && [ -f build/wavex-dm32.bin ]; then
    python3 tools/make_flasher.py "$version"
  fi
fi

[ -f build/wavex-dm32.bin ] || { echo "release-build: missing build/wavex-dm32.bin" >&2; exit 1; }
[ -f build/wavex-dm32-baofeng.bin ] || { echo "release-build: missing build/wavex-dm32-baofeng.bin" >&2; exit 1; }

cp build/wavex-dm32.bin "$out/galena-$version-dm32.bin"
cp build/wavex-dm32-baofeng.bin "$out/galena-$version-dm32-baofeng.bin"
if [ -f build/wavex-dm32-installer.html ]; then
  # The standalone installer ships alone and is opened from disk, where a browser refuses module imports, so it is
  # flattened by the same step that flattens the folder's pages (make_flasher.py already wrote the flat form).
  cp build/wavex-dm32-installer.html "$out/galena-$version-installer.html"
  python3 tools/galena/inline-pages.py "$out/galena-$version-installer.html"
fi

# The offline web app folder (its own start page and SHA256SUMS). It runs after the installer is built, so a
# release that has one lists it; without one the folder holds the three plain pages.
GALENA_VERSION="$version" bash tools/galena/offline-build.sh

if [ ! -d flasher ]; then
  echo "release-build: flasher/ is absent; skipping Android flasher APK build."
else
  if [ -n "$signing_dir" ]; then
    (
      cd flasher
      GALENA_KEYSTORE_DIR="$signing_dir" ./gradlew --no-daemon --console=plain :app:assembleRelease
    )
    apk_src="$(find flasher -path '*/outputs/apk/release/*-release.apk' | head -n 1)"
    [ -n "$apk_src" ] && [ -f "$apk_src" ] || { echo "release-build: signed release APK not found under flasher/" >&2; exit 1; }
    cp "$apk_src" "$out/GalenaFlasher-$version.apk"
    printf 'version=%s\nsigned=yes\n' "$version" > "$out/FLASHER-BUILD.txt"
  else
    echo "release-build: warning: no signing key found; building unsigned APK (GALENA_REQUIRE_SIGNED!=1)." >&2
    (
      cd flasher
      ./gradlew --no-daemon --console=plain :app:assembleRelease
    )
    apk_src="$(find flasher -path '*/outputs/apk/release/*.apk' | head -n 1)"
    [ -n "$apk_src" ] && [ -f "$apk_src" ] || { echo "release-build: release APK not found under flasher/" >&2; exit 1; }
    cp "$apk_src" "$out/GalenaFlasher-$version-unsigned.apk"
    printf 'version=%s\nsigned=no\n' "$version" > "$out/FLASHER-BUILD.txt"
  fi
fi

commit_sha="$(git rev-parse HEAD 2>/dev/null || printf 'unknown')"
printf 'version=%s\ncommit=%s\n' "$version" "$commit_sha" > "$out/BUILD-INFO.txt"

(
  cd "$out"
  rm -f SHA256SUMS
  find . -maxdepth 1 -type f ! -name SHA256SUMS -printf '%f\n' | LC_ALL=C sort | xargs sha256sum > SHA256SUMS
)

echo "release-build: wrote $out"
