#!/usr/bin/env bash
# Build and test the Galena Flasher Android app inside a JDK 17 container or CI runner.
# Usage: bash tools/galena/flasher-build.sh [test] [debug] [release]
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$repo"

tasks=("$@")
[ "${#tasks[@]}" -gt 0 ] || tasks=(test debug)

export DEBIAN_FRONTEND=noninteractive
if ! command -v unzip >/dev/null || ! command -v curl >/dev/null; then
  (apt-get update -qq && apt-get install -y -qq unzip curl >/dev/null) 2>/dev/null || true
fi

cache="${FLASHER_CACHE:-$HOME/.cache/galena-flasher}"
mkdir -p "$cache"
export ANDROID_HOME="${ANDROID_HOME:-$cache/sdk}"
export GRADLE_USER_HOME="${GRADLE_USER_HOME:-$cache/gradle}"

if [ ! -x "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" ]; then
  tmp="$(mktemp -d)"
  curl -fsSL -o "$tmp/clt.zip" https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
  unzip -q "$tmp/clt.zip" -d "$tmp/clt"
  mkdir -p "$ANDROID_HOME/cmdline-tools"
  mv "$tmp/clt/cmdline-tools" "$ANDROID_HOME/cmdline-tools/latest"
  rm -rf "$tmp"
fi

sdkm="$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager"
if [ ! -d "$ANDROID_HOME/platforms/android-34" ]; then
  yes | "$sdkm" --licenses >/dev/null 2>&1 || true
  "$sdkm" "platforms;android-34" "build-tools;34.0.0" "platform-tools" >/dev/null
fi

gradle_bin="$cache/gradle-8.9/bin/gradle"
if [ ! -x "$gradle_bin" ]; then
  tmp="$(mktemp -d)"
  curl -fsSL -o "$tmp/g.zip" https://services.gradle.org/distributions/gradle-8.9-bin.zip
  unzip -q "$tmp/g.zip" -d "$cache"
  rm -rf "$tmp"
fi

cd "$repo/flasher"
echo "sdk.dir=$ANDROID_HOME" > local.properties

gradle_tasks=()
for t in "${tasks[@]}"; do
  case "$t" in
    test) gradle_tasks+=(:app:testDebugUnitTest) ;;
    debug) gradle_tasks+=(:app:assembleDebug) ;;
    release) gradle_tasks+=(:app:assembleRelease) ;;
    *) echo "flasher-build: unknown task: $t" >&2; exit 2 ;;
  esac
done

"$gradle_bin" --no-daemon --console=plain "${gradle_tasks[@]}"
