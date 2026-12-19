"""Regression tests for tools/shader_bench.sh --local lifecycle and deadlines."""
import os
import plistlib
import signal
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "tools/shader_bench.sh"


def make_mock_app(root: Path, bundle_id: str, script_body: str) -> Path:
    app = root / "MockGame.app"
    macos = app / "Contents/MacOS"
    macos.mkdir(parents=True)
    with open(app / "Contents/Info.plist", "wb") as f:
        plistlib.dump({
            "CFBundleExecutable": "mock_gtaiv",
            "CFBundleIdentifier": bundle_id,
            "CFBundlePackageType": "APPL",
            "CFBundleVersion": "1",
        }, f)
    exe = macos / "mock_gtaiv"
    exe.write_text("#!/bin/sh\n" + script_body)
    exe.chmod(exe.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    subprocess.run(["codesign", "--force", "--sign", "-", str(app)],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return app


@unittest.skipUnless(sys.platform == "darwin", "macOS only")
class ShaderBenchLocalTests(unittest.TestCase):
    def _prep(self, d: Path, body: str):
        app = make_mock_app(d, f"org.example.benchtest.{os.getpid()}.{int(time.time()*1000)%100000}", body)
        game = d / "game"
        game.mkdir()
        save = d / "SGTA400"
        save.write_bytes(b"save")
        work = d / "work"
        out = d / "out"
        return app, game, save, work, out

    def test_placement_and_bounded_play_deadline(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            # Prints placement immediately, then sleeps 30s unless stopped by runner.
            body = (
                'echo "load: loading screen down at 0.10 s"\n'
                'echo "gfx: first scene at t=0.20 s (since the process started; the device made at t=0.05 s)"\n'
                'echo "warning: gtaiv: bench: player placed at -421.90,1494.00,18.90 heading 90.0"\n'
                'echo "gfx: pipeline 1 (key 000000000000abcd, frame 5) compiled in 25.0 ms (0 built ahead so far)"\n'
                'sleep 30\n'
            )
            app, game, save, work, out = self._prep(d, body)
            t0 = time.monotonic()
            r = subprocess.run(
                [str(SCRIPT), "warm", "--local", "--app", str(app), "--game-dir", str(game),
                 "--save", str(save), "--work", str(work), "--out", str(out),
                 "--play", "1", "--start-timeout", "5"],
                capture_output=True, text=True, timeout=15,
            )
            dt = time.monotonic() - t0
            self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
            self.assertLess(dt, 10.0, f"runner should stop after --play 1, took {dt:.1f}s")
            self.assertFalse((work / ".lock").exists())

    def test_missing_marker_hits_start_timeout(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            app, game, save, work, out = self._prep(d, "sleep 30\n")
            t0 = time.monotonic()
            r = subprocess.run(
                [str(SCRIPT), "warm", "--local", "--app", str(app), "--game-dir", str(game),
                 "--save", str(save), "--work", str(work), "--out", str(out),
                 "--play", "1", "--start-timeout", "2"],
                capture_output=True, text=True, timeout=15,
            )
            dt = time.monotonic() - t0
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("no scene in 2 s", r.stderr)
            self.assertLess(dt, 10.0)
            self.assertFalse((work / ".lock").exists())

    def test_early_exit_returns_failure(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            app, game, save, work, out = self._prep(d, "exit 3\n")
            r = subprocess.run(
                [str(SCRIPT), "warm", "--local", "--app", str(app), "--game-dir", str(game),
                 "--save", str(save), "--work", str(work), "--out", str(out),
                 "--play", "1", "--start-timeout", "5"],
                capture_output=True, text=True, timeout=15,
            )
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("ended by itself", r.stderr)
            self.assertFalse((work / ".lock").exists())

    def test_interrupt_stops_child_and_removes_lock(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            app, game, save, work, out = self._prep(d, "sleep 30\n")
            with subprocess.Popen(
                [str(SCRIPT), "warm", "--local", "--app", str(app), "--game-dir", str(game),
                 "--save", str(save), "--work", str(work), "--out", str(out),
                 "--play", "10", "--start-timeout", "20"],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            ) as p:
                deadline = time.monotonic() + 8.0
                while not (work / ".lock").exists() and time.monotonic() < deadline:
                    time.sleep(0.1)
                self.assertTrue((work / ".lock").exists())
                time.sleep(0.5)
                p.send_signal(signal.SIGINT)
                p.wait(timeout=10)
                self.assertNotEqual(p.returncode, 0)
            self.assertFalse((work / ".lock").exists())

    def test_two_consecutive_runs(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            body = (
                'echo "warning: gtaiv: bench: player placed at -421.90,1494.00,18.90 heading 90.0"\n'
                'sleep 30\n'
            )
            app, game, save, work, out = self._prep(d, body)
            r = subprocess.run(
                [str(SCRIPT), "warm,warm", "--local", "--app", str(app), "--game-dir", str(game),
                 "--save", str(save), "--work", str(work), "--out", str(out),
                 "--play", "1", "--start-timeout", "5"],
                capture_output=True, text=True, timeout=20,
            )
            self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
            self.assertFalse((work / ".lock").exists())


if __name__ == "__main__":
    unittest.main()
