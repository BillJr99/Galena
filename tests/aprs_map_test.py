# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the same APRS screens with and without the highway layer."""
import os
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory


def frame(script, roads, output):
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_NO_ROADS="0" if roads else "1")
    subprocess.run(["build/sim", script, output], env=env, check=True)
    pixels = output.read_bytes()
    assert len(pixels) == 240 * 320 * 2
    return pixels


def compare(name, script, output):
    base = frame(script, False, output)
    actual = frame(script, True, output)
    if name not in {"manual", "automatic", "east_inside"}:
        assert base == actual, name
        return
    changed = [(i % 240 - 10, i // 240 - 5) for i in range(240 * 320)
               if base[2*i:2*i+2] != actual[2*i:2*i+2]]
    roads = [(x, y) for x, y in changed if y < 263]
    assert roads, name
    assert all((x-110)**2 + (y-166)**2 < 96**2 for x, y in roads), name
    assert any(279 <= y < 294 for _, y in changed), "help"
    assert any(294 <= y < 309 for _, y in changed), "attribution"
    assert all(0 <= x < 220 and 0 <= y < 310 for x, y in changed), name


center = "fix:3995500,-7516500 open:207 "
cases = {
    "manual": center + "0 up",
    "automatic": center + "0",
    "group": center + "5 # up",
    "missing": "open:207 0 up",
    "zoom": center + "0 up up",
    "distant": "gps open:207 0 up",
    "east_inside": "fix:3995500,-7515000 open:207 0 up",
    "north": "fix:4022001,-7516500 open:207 0 up",
    "south": "fix:3968999,-7516500 open:207 0 up",
    "east": "fix:3995500,-7482199 open:207 0 up",
    "west": "fix:3995500,-7550801 open:207 0 up",
}
with TemporaryDirectory() as tmp:
    for name, script in cases.items():
        compare(name, script, Path(tmp) / "frame.rgb")
print("APRS highway layer: 11 simulator comparisons passed")
