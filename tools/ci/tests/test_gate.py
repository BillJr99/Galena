# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for G2-1 CI scaffolding: limits.toml, Dockerfile.build, workflow, gate.sh."""
import os
import subprocess
import tomllib
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


class GateScaffoldingTest(unittest.TestCase):
    def test_limits_toml_defines_flash_and_ram_bounds(self):
        path = os.path.join(ROOT, "tools", "ci", "limits.toml")
        self.assertTrue(os.path.isfile(path), "tools/ci/limits.toml missing")
        with open(path, "rb") as f:
            data = tomllib.load(f)
        self.assertEqual(data["firmware"]["flash_bytes"], 901_120)
        self.assertEqual(data["firmware"]["ram_limit_addr"].lower(), "0x00043a00")

    def test_dockerfile_build_exists(self):
        path = os.path.join(ROOT, "tools", "ci", "Dockerfile.build")
        self.assertTrue(os.path.isfile(path), "tools/ci/Dockerfile.build missing")
        with open(path, encoding="utf-8") as f:
            text = f.read()
        self.assertIn("python3", text)
        self.assertIn("gcc", text)

    def test_gate_sh_checks_only_passes(self):
        gate = os.path.join(ROOT, "tools", "ci", "gate.sh")
        self.assertTrue(os.path.isfile(gate), "tools/ci/gate.sh missing")
        res = subprocess.run(["bash", gate, "checks"], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)


if __name__ == "__main__":
    unittest.main()
