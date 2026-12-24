#!/bin/bash
# Test for tools/galena/screenshots/mkshots.sh (card galena-readme-1215).
# Runs mkshots.sh against a stub sim that writes a canned framebuffer, then
# asserts (a) mkshots exits 0, (b) every requested shot became a PNG,
# (c) an unrelated pre-existing directory survives, and (d) no
# galena-shots-* temp dir is left behind -- on success and on failure.
# A stale temp dir plus a reused PID must never let one run delete
# another run's files, so the collision case creates galena-shots-$BASHPID
# synchronously before exec-ing mkshots.sh under that exact PID.
# Needs only bash and python3, no toolchain and no radio code.
# SPDX-License-Identifier: GPL-3.0-or-later
set -u
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
export TMPDIR="$T/work"
mkdir -p "$TMPDIR"

# Stub sim: writes a blank 240x320 RGB565 frame unless STUB_FAIL_SHOT
# matches the 1-based invocation count, in which case it exits 9 to
# simulate a generator failure. STUB_SILENT_SHOT makes the sim exit 0
# while writing nothing, simulating a shot that silently produces no
# framebuffer.
cat > "$T/stub-sim.sh" << EOF
#!/bin/bash
n=0
[ -f "$T/stub-count" ] && n=\$(cat "$T/stub-count")
n=\$((n + 1))
echo "\$n" > "$T/stub-count"
if [ "\${STUB_FAIL_SHOT:-0}" = "\$n" ]; then exit 9; fi
if [ "\${STUB_SILENT_SHOT:-0}" = "\$n" ]; then exit 0; fi
head -c 153600 /dev/zero > "\$2"
EOF
chmod +x "$T/stub-sim.sh"

SHOTS=$(grep -c '^shot ' "$HERE/mkshots.sh")
fails=0
[ "$SHOTS" -ge 10 ] || { echo "FAIL: only $SHOTS direct shots in mkshots.sh"; fails=$((fails + 1)); }

# Case 1, success path: everything the generator makes must land, the
# canary must survive, and nothing temporary may remain.
canary="$TMPDIR/keepme"
mkdir -p "$canary"
rm -f "$T/stub-count"
bash "$HERE/mkshots.sh" "$T/stub-sim.sh" "$T/out" > "$T/run1.log" 2>&1
rc=$?
[ "$rc" -eq 0 ] || { echo "FAIL: success path exits $rc, want 0"; fails=$((fails + 1)); }
n=$(ls "$T/out"/*.png 2>/dev/null | wc -l)
[ "$n" -ge 20 ] || { echo "FAIL: $n PNGs, want >= 20"; fails=$((fails + 1)); }
[ -d "$canary" ] || { echo "FAIL: unrelated pre-existing dir removed on success"; fails=$((fails + 1)); }
left=$(find "$T/work" -maxdepth 1 -name 'galena-shots-*' | wc -l)
[ "$left" -eq 0 ] || { echo "FAIL: $left galena-shots-* temp dir(s) left on success"; fails=$((fails + 1)); }

# Case 2, stale-dir collision: pre-create galena-shots-$BASHPID before
# exec-ing mkshots.sh under that exact PID. A regression to PID-based
# galena-shots-$$ deletes victim.txt and fails this test; mktemp -d
# creates a distinct directory and leaves the planted canary intact.
rm -f "$T/stub-count"
(
  plant="$TMPDIR/galena-shots-$BASHPID"
  mkdir -p "$plant"
  echo precious > "$plant/victim.txt"
  echo "$plant" > "$T/case2-plant"
  exec bash "$HERE/mkshots.sh" "$T/stub-sim.sh" "$T/out2" > "$T/run2.log" 2>&1
)
rc=$?
plant="$(cat "$T/case2-plant")"
[ "$rc" -eq 0 ] || { echo "FAIL: collision case exits $rc, want 0"; fails=$((fails + 1)); }
[ -f "$plant/victim.txt" ] || { echo "FAIL: stale temp dir contents deleted on PID reuse"; fails=$((fails + 1)); }
rm -rf "$plant"
left=$(find "$T/work" -maxdepth 1 -name 'galena-shots-*' | wc -l)
[ "$left" -eq 0 ] || { echo "FAIL: $left galena-shots-* temp dir(s) left on collision case"; fails=$((fails + 1)); }

# Case 3, generator failure: the failure must surface (nonzero), the
# canary must survive, and nothing temporary may remain.
rm -f "$T/stub-count"
export STUB_FAIL_SHOT=7
bash "$HERE/mkshots.sh" "$T/stub-sim.sh" "$T/out3" > "$T/run3.log" 2>&1
rc=$?
[ "$rc" -ne 0 ] || { echo "FAIL: generator failure exits 0, want nonzero"; fails=$((fails + 1)); }
[ -d "$canary" ] || { echo "FAIL: unrelated pre-existing dir removed on failure"; fails=$((fails + 1)); }
left=$(find "$T/work" -maxdepth 1 -name 'galena-shots-*' | wc -l)
[ "$left" -eq 0 ] || { echo "FAIL: $left galena-shots-* temp dir(s) left on failure"; fails=$((fails + 1)); }

# Case 4, silent no-write: the sim exits 0 but writes no framebuffer for
# one shot. mkshots must fail and must not copy a partial catalogue over
# the output dir.
rm -f "$T/stub-count"
mkdir -p "$T/out4"
echo stale > "$T/out4/settings.png"
export STUB_SILENT_SHOT=4
bash "$HERE/mkshots.sh" "$T/stub-sim.sh" "$T/out4" > "$T/run4.log" 2>&1
rc=$?
[ "$rc" -ne 0 ] || { echo "FAIL: silent no-write exits 0, want nonzero"; fails=$((fails + 1)); }
left=$(ls "$T/out4"/*.png 2>/dev/null | wc -l)
[ "$left" -eq 1 ] || { echo "FAIL: partial catalogue copied on silent failure: $left files, want 1 (the stale one only)"; fails=$((fails + 1)); }
left=$(find "$T/work" -maxdepth 1 -name 'galena-shots-*' | wc -l)
[ "$left" -eq 0 ] || { echo "FAIL: $left galena-shots-* temp dir(s) left on silent failure"; fails=$((fails + 1)); }

if [ "$fails" -eq 0 ]; then
  echo "mkshots test: OK (canary kept, no temp dirs left, silent failure caught)"
fi
exit "$fails"
