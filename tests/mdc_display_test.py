# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise Home and Signals using only a synthetic ID database."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def render(folder, label, keys):
    image = folder / "flash.bin"
    screen = folder / "screen.rgb565"
    with image.open("wb") as out:
        out.seek(0x800000)
        out.write(struct.pack("<4sIB7x4sBH7s", b"WXID", 0, 24, b"MDC1", 1, 0x1234, label))
        out.truncate(0x800000 + 4096)
    result = subprocess.run(
        [os.environ.get("SIM", "build/sim"), keys, screen],
        env=dict(os.environ, SIM_FLASH=str(image), SIM_POKE="v0=0,x52=1,f=1"),
        capture_output=True, check=True, text=True,
    )
    return result.stdout, screen.read_bytes()


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    home = "mdc:1234 t:1000 mdchome"
    assert "MDC LOCAL" in render(folder, b"LOCAL", home)[0]
    assert "MDC 1234" in render(folder, b"", home)[0]
    assert "MDC ABCD" in render(folder, b"LOCAL", "mdc:abcd t:1000 mdchome")[0]

    # Tile 15 is Signals. Only its heading may change, never the ID and PTT row.
    keys = "mdc:1234 t:1000 open:15"
    plain = render(folder, b"", keys)[1]
    named = render(folder, b"WWWWWWW", keys)[1]
    assert len(plain) == len(named) == 240 * 320 * 2
    changed = {i // 2 for i, (a, b) in enumerate(zip(plain, named)) if a != b}
    assert changed, "Signals did not show the name"
    # Simulator panel origin is (10, 5). The header starts at y=126.
    assert all(14 <= i % 240 - 10 < 210 and 126 <= i // 240 - 5 < 142 for i in changed)
    print("MDC Home names, hex fallback and Signals heading passed")
