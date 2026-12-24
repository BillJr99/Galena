#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Galena CI gate runner (checks | quick | full).
set -euo pipefail

# The browser image the channel page test runs in; a runner without it skips that one check.
CHANNELS_CI_IMAGE="${CHANNELS_CI_IMAGE:-firecrawl-playwright-service:latest}"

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

# The page's own test needs a browser. It runs in the CI image that carries one, through Docker; a runner
# without that image still runs every other check.
if docker image inspect "$CHANNELS_CI_IMAGE" >/dev/null 2>&1; then
  echo "[gate] channel page in a browser"
  docker run --rm -v "$PWD":/app -w /app "$CHANNELS_CI_IMAGE"     node --test tools/galena/channels.page.test.mjs
else
  echo "[gate] channel page skipped (no browser image; set CHANNELS_CI_IMAGE)"
fi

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
