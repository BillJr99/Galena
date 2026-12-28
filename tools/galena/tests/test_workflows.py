#!/usr/bin/env python3
"""Lint and structure tests for Galena GitHub Actions workflows and release docs."""

from __future__ import annotations

import re
import subprocess
import tempfile
import unittest
from pathlib import Path

import yaml

REPO_ROOT = Path(__file__).resolve().parents[3]
CI_YML = REPO_ROOT / ".github" / "workflows" / "ci.yml"
RELEASE_YML = REPO_ROOT / ".github" / "workflows" / "galena-release.yml"
RELEASE_README = REPO_ROOT / "release" / "README.md"
DEVELOPING = REPO_ROOT / "DEVELOPING.md"
ALLOW_FILE = REPO_ROOT / ".github" / "leak-allow-emails.txt"


class GalenaWorkflowsTest(unittest.TestCase):
    def test_ci_workflow_parses_and_stays_lean(self) -> None:
        self.assertTrue(CI_YML.is_file(), f"missing {CI_YML}")
        raw = CI_YML.read_text(encoding="utf-8")
        data = yaml.safe_load(raw)
        on_cfg = data.get("on") or data.get(True)
        self.assertIn("push", on_cfg)
        self.assertIn("pull_request", on_cfg)
        self.assertTrue(data.get("concurrency", {}).get("cancel-in-progress"))
        # builds-when-needed-1227 item 4: a push whose branch has an open pull request is skipped
        # by the push-has-open-pr job, not by merging concurrency groups. Distinct merge checks
        # per base, tags and dispatches keep their own runs.
        self.assertEqual(data.get("concurrency", {}).get("group"), "ci-${{ github.ref }}")
        self.assertEqual(data.get("permissions"), {"contents": "read", "pull-requests": "read"})
        check = data["jobs"]["push-has-open-pr"]
        self.assertEqual(check["if"], "github.event_name == 'push'")
        for name in ("build-and-test", "js-tests"):
            self.assertEqual(data["jobs"][name]["needs"], "push-has-open-pr", name)
            self.assertIn("needs.push-has-open-pr.outputs.skip != 'true'", data["jobs"][name]["if"], name)
        script = REPO_ROOT / "tools" / "ci" / "push_has_open_pr.py"
        self.assertTrue(script.is_file(), f"missing {script}")
        for job_name, job in data["jobs"].items():
            self.assertNotIn("matrix", job.get("strategy", {}), f"{job_name} must not use a matrix")
        self.assertIn("make sim", raw)
        self.assertIn("make test", raw)
        self.assertIn("make all", raw)
        self.assertIn("AMBE", raw)
        self.assertIn("run: python3 tools/ci/check_leaks.py --tracked\n", raw)
        self.assertIn("GMRS", raw)

    def test_release_workflow_parses_fails_closed_and_publishes_draft(self) -> None:
        self.assertTrue(RELEASE_YML.is_file(), f"missing {RELEASE_YML}")
        raw = RELEASE_YML.read_text(encoding="utf-8")
        data = yaml.safe_load(raw)
        on_cfg = data.get("on") or data.get(True)
        self.assertIn("workflow_dispatch", on_cfg)
        self.assertIn("tags", on_cfg.get("push", {}))
        self.assertNotIn("branches", on_cfg.get("push", {}))
        self.assertNotIn("pull_request", on_cfg)
        self.assertTrue(data.get("concurrency", {}).get("cancel-in-progress"))
        for job_name, job in data["jobs"].items():
            self.assertNotIn("matrix", job.get("strategy", {}), f"{job_name} must not use a matrix")
        self.assertIn("secrets.GALENA_KEYSTORE_B64", raw)
        self.assertIn("secrets.GALENA_SIGNING_PROPERTIES", raw)
        self.assertIn("RUNNER_TEMP", raw)
        self.assertIn("chmod 700", raw)
        self.assertIn("chmod 600", raw)
        self.assertIn("--draft", raw)
        self.assertIn("--notes", raw)
        self.assertIn("SHA256SUMS", raw)

    def test_docs_exist_and_avoid_em_dashes(self) -> None:
        for path in (CI_YML, RELEASE_YML, RELEASE_README, DEVELOPING):
            self.assertTrue(path.is_file(), f"missing {path}")
            text = path.read_text(encoding="utf-8")
            self.assertNotIn("\u2014", text, f"em dash found in {path}")

    def test_cache_steps_include_restore_keys(self) -> None:
        for wf in (CI_YML, RELEASE_YML):
            data = yaml.safe_load(wf.read_text(encoding="utf-8"))
            cache_steps = [
                s
                for job in data["jobs"].values()
                for s in job.get("steps", [])
                if str(s.get("uses", "")).startswith("actions/cache")
            ]
            self.assertTrue(cache_steps, f"no cache step in {wf}")
            for step in cache_steps:
                self.assertTrue(step.get("with", {}).get("restore-keys"), f"missing restore-keys in {wf}")

    def test_gmrs_and_encryption_guard_passes_current_tree_and_fails_regressions(self) -> None:
        data = yaml.safe_load(CI_YML.read_text(encoding="utf-8"))
        guard_step = next(
            s for s in data["jobs"]["build-and-test"]["steps"]
            if "GMRS" in str(s.get("name", ""))
        )
        script = guard_step["run"]
        # Must pass on the current repository tree without false-red CI.
        cur = subprocess.run(["bash", "-c", script], cwd=str(REPO_ROOT), capture_output=True, text=True)
        self.assertEqual(cur.returncode, 0, f"guard failed on real tree:\n{cur.stdout}\n{cur.stderr}")

        def run_guard(files: dict) -> subprocess.CompletedProcess:
            with tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                (t / "src").mkdir()
                (t / "sim").mkdir()
                for rel, text in files.items():
                    p = t / rel
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.write_text(text, encoding="utf-8")
                subprocess.run(["git", "-C", tmp, "init", "-q"], check=True)
                subprocess.run(["git", "-C", tmp, "add", "-A"], check=True)
                return subprocess.run(["bash", "-c", script], cwd=tmp, capture_output=True, text=True)

        # A GMRS reference outside the shipped files must fail even while src/crypt.c exists:
        # the encryption file's presence must not silence the GMRS check.
        gmrs = run_guard({
            "src/crypt.c": "// shipped encryption codec\n",
            "src/new_feature.c": "// GMRS channel\n",
        })
        self.assertNotEqual(gmrs.returncode, 0, "GMRS check must run while src/crypt.c is present")

        # Former GMRS and encryption files are no longer excluded once both features are removed.
        gmrs_radio = run_guard({"src/radio.c": "// GMRS channel\n"})
        self.assertNotEqual(gmrs_radio.returncode, 0, "GMRS check must fail in src/radio.c")

        enc_crypt = run_guard({"src/crypt.c": "// ARC4 key\n"})
        self.assertNotEqual(enc_crypt.returncode, 0, "encryption check must fail in src/crypt.c")

        # An encryption reference outside the shipped crypt files must fail once crypt.c is gone.
        enc = run_guard({"src/new_crypto.c": "// ARC4 key\n"})
        self.assertNotEqual(enc.returncode, 0, "encryption check must fail outside src/crypt.c")

    def test_leak_scan_passes_current_tree_and_catches_real_leaks(self) -> None:
        data = yaml.safe_load(CI_YML.read_text(encoding="utf-8"))
        leak_step = next(
            s for s in data["jobs"]["build-and-test"]["steps"]
            if "Leak scan" in str(s.get("name", ""))
        )
        script = leak_step["run"]
        cur = subprocess.run(["bash", "-c", script], cwd=str(REPO_ROOT), capture_output=True, text=True)
        self.assertEqual(cur.returncode, 0, f"leak scan (emails included) failed on real tree:\n{cur.stdout}\n{cur.stderr}")

        def run_leak(files: dict) -> subprocess.CompletedProcess:
            with tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                files = {".github/leak-allow-emails.txt": ALLOW_FILE.read_text(encoding="utf-8"), **files}
                for rel, text in files.items():
                    p = t / rel
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.write_text(text, encoding="utf-8")
                subprocess.run(["git", "-C", tmp, "init", "-q"], check=True)
                subprocess.run(["git", "-C", tmp, "add", "-A"], check=True)
                return subprocess.run(["bash", "-c", script], cwd=tmp, capture_output=True, text=True)

        # A private address that is not the radio pair; built at runtime so no real LAN address sits in the repo.
        bad_ip = run_leak({"notes.txt": "host " + ".".join(["192", "168", "77", "5"]) + "\n"})
        self.assertNotEqual(bad_ip.returncode, 0, "leak scan must fail on non-exempt RFC1918 IP")
        bad_addr = "@".join(["someone", "private-host.net"])
        bad_email = run_leak({"notes.txt": f"contact {bad_addr}\n"})
        self.assertNotEqual(bad_email.returncode, 0, "leak scan must fail on non-exempt email")
        # The DM-32 link-local pair and near misses, built at runtime so the repo holds no literal address.
        radio = ".".join(["10", "73", "0"])
        for ok in (radio + ".1", radio + ".2"):
            res = run_leak({"notes.txt": f"radio {ok}\n"})
            self.assertEqual(res.returncode, 0, f"leak scan must allow {ok}:\n{res.stdout}")
        for bad in (radio + ".3", radio + ".10", radio + ".12", radio + ".254"):
            res = run_leak({"notes.txt": f"host {bad}\n"})
            self.assertNotEqual(res.returncode, 0, f"leak scan must flag {bad}")
        # Allowlisted forms must pass: GitHub noreply, example domains, and every address in the allowlist file.
        for ok_mail in ("dev@noreply.github.com", "12345+someone@users.noreply.github.com",
                        "someone@example.com", "someone@example.org"):
            res = run_leak({"notes.txt": f"contact {ok_mail}\n"})
            self.assertEqual(res.returncode, 0, f"leak scan must allow {ok_mail}:\n{res.stdout}")
        listed = [l.strip() for l in ALLOW_FILE.read_text(encoding="utf-8").splitlines()
                  if l.strip() and not l.lstrip().startswith("#")]
        self.assertTrue(listed, "email allowlist file must name at least one address")
        for entry in listed:
            parts = entry.split()
            self.assertEqual(len(parts), 2, f"allowlist entry must be 'local domain': {entry!r}")
            addr = "@".join(parts)
            res = run_leak({".github/leak-allow-emails.txt": f"{entry}\n", "notes.txt": f"Copyright {addr}\n"})
            self.assertEqual(res.returncode, 0, f"leak scan must allow listed {addr}:\n{res.stdout}")
        # An unlisted address must still fail loudly, and a real one beside an allowed one must not be hidden.
        mixed_noreply = run_leak({"notes.txt": f"dev@noreply.github.com and {bad_addr}\n"})
        self.assertNotEqual(mixed_noreply.returncode, 0, "a noreply address must not exempt another email on its line")
        mixed_example = run_leak({"notes.txt": f"someone@example.com and {bad_addr}\n"})
        self.assertNotEqual(mixed_example.returncode, 0, "an example address must not exempt another email on its line")
        # An allowed address or notice on the same line must not hide a private one.
        lan = ".".join(["192", "168", "77", "5"])
        mixed_ip = run_leak({"notes.txt": f"radio {radio}.1 via {lan}\n"})
        self.assertNotEqual(mixed_ip.returncode, 0, "an allowed radio address must not exempt a LAN address on its line")
        first_allowed = "@".join(listed[0].split())
        mixed_mail = run_leak({"notes.txt": f"Copyright {first_allowed} and {bad_addr}\n"})
        self.assertNotEqual(mixed_mail.returncode, 0, "an allowed notice must not exempt another email on its line")

    def test_allowlist_and_workflow_tests_contain_no_literal_non_example_emails(self) -> None:
        # Neither the email allowlist nor this test file may embed literal non-example email addresses
        # (merge-train leak scans flag literal addresses in tracked files outside upstream C sources).
        email_re = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
        allowed_re = re.compile(r"(noreply\.github\.com|@example\.(com|org|invalid))$", re.IGNORECASE)
        for path in (ALLOW_FILE, Path(__file__)):
            hits = [
                m.group(0)
                for m in email_re.finditer(path.read_text(encoding="utf-8"))
                if not allowed_re.search(m.group(0))
            ]
            self.assertEqual(hits, [], f"literal non-example email(s) found in {path.name}: {hits}")

    def test_no_python_bytecode_tracked(self) -> None:
        tracked = subprocess.run(
            ["git", "ls-files"], cwd=str(REPO_ROOT), capture_output=True, text=True, check=True
        ).stdout.splitlines()
        bad = [p for p in tracked if p.endswith(".pyc") or "__pycache__/" in p]
        self.assertEqual(bad, [], f"compiled python bytecode must not be tracked: {bad}")

    def test_failclosed_shell_test_is_hermetic(self) -> None:
        # release-build.sh also searches the home folder for the owner's signing folder, so the shell test must own HOME.
        text = (REPO_ROOT / "tools" / "galena" / "tests" / "test_release_unsigned_failclosed.sh").read_text(encoding="utf-8")
        self.assertIn('export HOME="$TMP/home"', text, "the fail-closed test must not read the real HOME")

    def test_release_build_defaults_fail_closed_and_signing_dir_precedence(self) -> None:
        script = (REPO_ROOT / "tools" / "galena" / "release-build.sh").read_text(encoding="utf-8")
        self.assertIn('require_signed="${GALENA_REQUIRE_SIGNED:-1}"', script)
        dir_pos = script.find("GALENA_SIGNING_DIR")
        mount_pos = script.find("GALENA_SIGNING_MOUNT")
        self.assertGreater(dir_pos, 0)
        self.assertGreater(mount_pos, 0)
        self.assertLess(dir_pos, mount_pos, "GALENA_SIGNING_DIR must take precedence over GALENA_SIGNING_MOUNT")


if __name__ == "__main__":
    unittest.main()
