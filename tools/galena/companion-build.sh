#!/usr/bin/env bash
# Build and test the Galena Companion Android app inside a JDK 17 container or CI runner.
# Usage: bash tools/galena/companion-build.sh [test] [debug] [release]
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$repo"

tasks=("$@")
[ "${#tasks[@]}" -gt 0 ] || tasks=(test debug)

export DEBIAN_FRONTEND=noninteractive
if ! command -v unzip >/dev/null || ! command -v curl >/dev/null; then
  (apt-get update -qq && apt-get install -y -qq unzip curl >/dev/null) 2>/dev/null || true
fi

# A JDK 17 is required. Honour JAVA_HOME, else install a headless JDK 17.
if [ -n "${JAVA_HOME:-}" ] && [ -x "$JAVA_HOME/bin/javac" ]; then
  export PATH="$JAVA_HOME/bin:$PATH"
fi
if ! command -v javac >/dev/null; then
  (apt-get update -qq && apt-get install -y -qq openjdk-17-jdk-headless >/dev/null) 2>/dev/null || true
fi
if ! command -v javac >/dev/null; then
  echo "companion-build: a JDK 17 is required (javac not found and could not be installed)" >&2
  exit 1
fi

cache="${COMPANION_CACHE:-$HOME/.cache/galena-companion}"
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

cd "$repo/companion"
echo "sdk.dir=$ANDROID_HOME" > local.properties

gradle_tasks=()
for t in "${tasks[@]}"; do
  case "$t" in
    test) gradle_tasks+=(:app:testDebugUnitTest) ;;
    debug) gradle_tasks+=(:app:assembleDebug) ;;
    release) gradle_tasks+=(:app:assembleRelease) ;;
    *) echo "companion-build: unknown task: $t" >&2; exit 2 ;;
  esac
done

"$gradle_bin" --no-daemon --console=plain "${gradle_tasks[@]}"
