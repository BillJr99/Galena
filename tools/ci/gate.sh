#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Galena CI gate runner (checks | quick | full).
set -euo pipefail

MODE="${1:-quick}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"

echo "[gate] workflow trigger check"
python3 tools/ci/check_workflow_triggers.py --dir .github/workflows

echo "[gate] license and attribution check"
python3 tools/ci/check_licenses.py --root .

echo "[gate] untested warning check"
python3 tools/ci/check_warning.py --root .

echo "[gate] listen session check (runs the page in node)"
command -v node >/dev/null 2>&1 || { apt-get update -qq >/dev/null 2>&1; apt-get install -y -qq nodejs >/dev/null 2>&1 || true; }   # a host with no node: the check reports SKIP
python3 tools/ci/check_page_listen.py --root .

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
python3 -m unittest discover -s tools/tests

echo "[gate] companion Android app unit tests"
bash tools/galena/companion-build.sh test debug

echo "[gate] shared formats (MIT, Node tests)"
bash tools/ci/shared-tests.sh

echo "[gate] frozen channel vectors match the shared module"
node tools/channels/freeze-channels.mjs --check

echo "[gate] web app and tool unit tests"
node --test tools/galena/channels.test.mjs
node --test tools/galena/qdmr.test.mjs
node --test tools/galena/mdc-header-web.test.mjs
node --test tools/galena/dm32-backup.test.mjs
node --test tools/galena/codec-module.test.mjs
node --test tools/galena/codec-loader.page.test.mjs

echo "[gate] backup manifest rules and both pages' wiring"
node --test shared/backup/manifest.test.mjs
node --test tools/galena/flasher-backup.page.test.mjs
node --test tools/galena/backup-manifest.page.test.mjs

echo "[gate] offline web app folder loads nothing from the network"
bash tools/galena/tests/test_offline_build.sh

# These two need a browser. GitHub Actions runs them on every push (.github/workflows/ci.yml).
echo "[gate] channels.page.test.mjs, offline-file.page.test.mjs: runs in Actions"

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
