#!/usr/bin/env python3
"""Offline regression tests for ViPER lifecycle logs (no PipeWire/audio started)."""
from __future__ import annotations

from contextlib import redirect_stderr
from datetime import datetime
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
import viper_output_monitor

STAMP = re.compile(r"^\[(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}[+-]\d{2}:\d{2})\]")
LOGGER = re.compile(r"(?ms)^backend_pid=\$\$\nexec > >\(\n.*?^\) 2>&1$")


def check_stamp(line: str) -> None:
    match = STAMP.match(line)
    if not match:
        raise AssertionError(f"missing timestamp: {line!r}")
    assert datetime.fromisoformat(match.group(1)).utcoffset() is not None


class BackendLifecycleLogTests(unittest.TestCase):
    def test_supervisor_source_is_valid_python(self):
        path = ROOT / "src/viper_backend_supervisor.py"
        # Parse without executing or touching the current audio session.
        compile(path.read_text(encoding="utf-8"), str(path), "exec")

    def test_native_lifecycle_timestamp_record(self):
        with tempfile.TemporaryDirectory() as tmp:
            with patch.dict(os.environ, {"XDG_STATE_HOME": tmp}):
                subprocess.run([sys.executable, str(ROOT / "src/viper_log_retention.py"),
                                "record", "test backend stop requested"], check=True)
            line = (Path(tmp) / "viper4linux/backend.log").read_text().strip()
            check_stamp(line)
            self.assertIn("[native-lifecycle] test backend stop requested", line)

    def test_output_monitor_timestamp(self):
        output = io.StringIO()
        with redirect_stderr(output):
            viper_output_monitor.log_message("backend no longer detected")
        line = output.getvalue().strip()
        check_stamp(line)
        self.assertIn("[output-monitor pid=", line)
        self.assertIn("backend no longer detected", line)

    def test_both_launchers_keep_marked_child_and_single_instance_lock(self):
        for path, helper in (
            ("scripts/start.sh", "src/viper_backend_supervisor.py"),
            ("packaging/arch/start-backend",
             "/usr/lib/viper4linux/viper_backend_supervisor.py"),
        ):
            with self.subTest(script=path):
                source = (ROOT / path).read_text()
                self.assertIn("flock -n 9", source)
                self.assertIn("-u VIPER_CLEAN_INSTANCE -u VIPER_BACKEND_FINGERPRINT", source)
                self.assertIn("--fingerprint", source)
                self.assertIn("python3 " + helper, source)
                self.assertIn("pipewire -c filter-chain.conf", source)
                self.assertNotIn("backend_pid=$$", source)

    def _dummy(self, tmp: str, code: str) -> subprocess.Popen:
        environment = {**os.environ, "XDG_STATE_HOME": str(Path(tmp) / "state"),
                       "XDG_CONFIG_HOME": str(Path(tmp) / "config"),
                       "VIPER_TEST_LOCK": str(Path(tmp) / "backend.lock")}
        bash = ('exec 9>"$VIPER_TEST_LOCK"; flock -n 9; '
                'exec python3 "$1" "$2" "$3" "$4" "$5" -c "$6"')
        return subprocess.Popen(["bash", "-c", bash, "viper-log-test",
                                 str(ROOT / "src/viper_backend_supervisor.py"),
                                 "--fingerprint", "dummy-test-fingerprint", "--",
                                 sys.executable, code],
                                env=environment, stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.PIPE, text=True)

    def _records(self, tmp: str, needle: str) -> list[str]:
        path = Path(tmp) / "state/viper4linux/backend.log"
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            if path.exists():
                lines = path.read_text().splitlines()
                if any(needle in line for line in lines):
                    return lines
            time.sleep(0.02)
        self.fail(f"No backend log message: {needle}")

    def test_supervisor_reports_exit_codes_and_stdout(self):
        for code in (0, 7):
            with self.subTest(exit_code=code), tempfile.TemporaryDirectory() as tmp:
                child_code = ("import sys; print('dummy stdout', flush=True); "
                              "print('dummy stderr', file=sys.stderr, flush=True); "
                              f"sys.exit({code})")
                supervisor = self._dummy(tmp, child_code)
                try:
                    self.assertEqual(supervisor.wait(timeout=6), code,
                                     supervisor.stderr.read())
                    lines = self._records(tmp, f"backend exited: status {code}")
                    self.assertEqual(len(lines), 5, lines)
                    for line in lines:
                        check_stamp(line)
                        self.assertRegex(line, r"\[backend pid=\d+\]")
                    self.assertNotIn(f"[backend pid={supervisor.pid}]", lines[0])
                    self.assertIn("backend supervision started", lines[0])
                    self.assertTrue(any("dummy stdout" in line for line in lines))
                    self.assertTrue(any("dummy stderr" in line for line in lines))
                    self.assertIn("output stream closed", lines[-2])
                    self.assertIn(f"backend exited: status {code}", lines[-1])
                finally:
                    if supervisor.poll() is None:
                        supervisor.kill()
                        supervisor.wait()
                    supervisor.stderr.close()

    def test_supervisor_records_actual_sigterm_of_dummy_child(self):
        import signal
        with tempfile.TemporaryDirectory() as tmp:
            supervisor = self._dummy(tmp,
                "import time; print('dummy ready', flush=True); time.sleep(30)")
            try:
                lines = self._records(tmp, "dummy ready")
                match = re.search(r"\[backend pid=(\d+)\]", lines[0])
                self.assertIsNotNone(match)
                child_pid = int(match.group(1))
                status = Path(f"/proc/{child_pid}/status").read_text()
                parent = re.search(r"(?m)^PPid:\s*(\d+)$", status)
                self.assertIsNotNone(parent)
                self.assertEqual(int(parent.group(1)), supervisor.pid)
                # Only signal the disposable child verified above.
                os.kill(child_pid, signal.SIGTERM)
                self.assertEqual(supervisor.wait(timeout=6), 128 + signal.SIGTERM,
                                 supervisor.stderr.read())
                lines = self._records(tmp, "backend exited: signal SIGTERM (15)")
                self.assertIn("output stream closed", lines[-2])
            finally:
                if supervisor.poll() is None:
                    supervisor.kill()
                    supervisor.wait()
                supervisor.stderr.close()


if __name__ == "__main__":
    unittest.main()
