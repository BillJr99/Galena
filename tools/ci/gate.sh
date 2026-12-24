#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Galena CI gate runner (checks | quick | full).
set -euo pipefail

# The browser image the channel page test runs in: Microsoft's own Playwright image, at the same version the test
# pins, so a pull of the default always succeeds. A private or misspelled image here would fail every gate run.
CHANNELS_PLAYWRIGHT_VERSION="${CHANNELS_PLAYWRIGHT_VERSION:-1.58.1}"
CHANNELS_CI_IMAGE="${CHANNELS_CI_IMAGE:-mcr.microsoft.com/playwright:v${CHANNELS_PLAYWRIGHT_VERSION}-noble}"
# A runner with no browser must say so and FAIL this step (CHANNELS_CI_MISSING=fail, the default) rather than let
# the page's wiring go unchecked. `warn` keeps the old behaviour for a host that cannot run a browser at all.
CHANNELS_CI_MISSING="${CHANNELS_CI_MISSING:-fail}"

MODE="${1:-quick}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"

echo "[gate] workflow trigger check"
python3 tools/ci/check_workflow_triggers.py --dir .github/workflows

echo "[gate] license and attribution check"
python3 tools/ci/check_licenses.py --root .

echo "[gate] untested warning check"
python3 tools/ci/check_warning.py --root .

echo "[gate] leak check on CI files"
python3 tools/ci/check_leaks.py --tracked \
  .github/workflows/galena-ci.yml \
  tools/ci/Dockerfile.build \
  tools/ci/limits.toml \
  tools/ci/gate.sh

if [ "$MODE" = "checks" ]; then
  echo "[gate] checks OK"
  exit 0
fi

echo "[gate] CI python unit tests"
python3 -m unittest discover -s tools/ci/tests

echo "[gate] shared formats (MIT, Node tests)"
bash tools/ci/shared-tests.sh

echo "[gate] web app and tool unit tests"
node --test tools/galena/channels.test.mjs

# The page's own test needs a browser. It runs in Microsoft's Playwright image, which carries both the driver and
# the browser. A runner without any way to run it fails this step by default: a skipped wiring test would let a
# broken page through unnoticed. CHANNELS_CI_MISSING=warn keeps the old skip for such a host.
run_page_test() {
  if docker image inspect "$CHANNELS_CI_IMAGE" >/dev/null 2>&1; then
    echo "[gate] channel page in a browser ($CHANNELS_CI_IMAGE)"
    docker run --rm -v "$PWD":/app -w /app "$CHANNELS_CI_IMAGE"     node --test tools/galena/channels.page.test.mjs
    return
  fi
  # No image: install the pinned Playwright and its browser on this host, then run here.
  if command -v node >/dev/null 2>&1 && command -v npm >/dev/null 2>&1; then
    echo "[gate] no $CHANNELS_CI_IMAGE: installing playwright@$CHANNELS_PLAYWRIGHT_VERSION locally"
    npm install "playwright@$CHANNELS_PLAYWRIGHT_VERSION" >/dev/null 2>&1 || true
    npx playwright install --with-deps chromium >/dev/null 2>&1 || true
    if [ -d node_modules/playwright ]; then
      echo "[gate] channel page in a browser (local playwright)"
      CHANNELS_DRIVER="$PWD/node_modules/playwright/index.js" \
        node --test tools/galena/channels.page.test.mjs
      return
    fi
  fi
  echo "[gate] channel page NOT RUN: no $CHANNELS_CI_IMAGE and no local playwright (set CHANNELS_CI_IMAGE or CHANNELS_CI_MISSING=warn)" >&2
  [ "$CHANNELS_CI_MISSING" = warn ] && { echo "[gate] channel page skipped (CHANNELS_CI_MISSING=warn)"; return; }
  exit 1
}
run_page_test

if [ "$MODE" = "quick" ]; then
  echo "[gate] quick OK"
  exit 0
fi

if [ "$MODE" = "full" ]; then
  echo "[gate] host simulator and tests"
  make sim
  make test
  echo "[gate] full OK"
  exit 0
fi

echo "usage: $0 [checks|quick|full]" >&2
exit 2
