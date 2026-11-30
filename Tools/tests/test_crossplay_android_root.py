"""Regression tests for restoring the owned Android emulator's ADB UID."""

from types import SimpleNamespace
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import test_crossplay as crossplay


class AdbRootCleanupTests(unittest.TestCase):
    def setUp(self):
        self.uid = "2000"
        self.calls = []

        def adb(*args, **kwargs):
            self.calls.append(args)
            if args == ("root",):
                self.uid = "0"
            elif args == ("unroot",):
                self.uid = "2000"
            return SimpleNamespace(stdout="")

        def shell(*args, **kwargs):
            if args == ("id", "-u"):
                return SimpleNamespace(stdout=f"{self.uid}\n")
            return SimpleNamespace(stdout="")

        self.adb = adb
        self.shell = shell

    def _start_rooted_scope(self):
        start = getattr(crossplay, "start_adb_root", None)
        run = getattr(crossplay, "run_with_adb_cleanup", None)
        self.assertTrue(callable(start), "crossplay must register cleanup after requesting adb root")
        self.assertTrue(callable(run), "crossplay must run cleanup after success and failure")
        start(self.adb, self.shell)
        return run

    def test_successful_crossplay_restores_the_original_shell_uid(self):
        run = self._start_rooted_scope()

        observed = run(lambda: self.uid)

        self.assertEqual(observed, "0")
        self.assertEqual(self.uid, "2000")
        self.assertEqual(self.calls, [("root",), ("wait-for-device",),
                                      ("unroot",), ("wait-for-device",)])

    def test_failed_crossplay_still_restores_the_original_shell_uid(self):
        run = self._start_rooted_scope()

        def fail():
            raise RuntimeError("crossplay failed")

        with self.assertRaisesRegex(RuntimeError, "crossplay failed"):
            run(fail)

        self.assertEqual(self.uid, "2000")
        self.assertEqual(self.calls[-2:], [("unroot",), ("wait-for-device",)])

    def test_an_already_rooted_shell_is_left_rooted(self):
        self.uid = "0"
        run = self._start_rooted_scope()

        run(lambda: self.uid)

        self.assertEqual(self.uid, "0")
        self.assertEqual(self.calls, [])


if __name__ == "__main__":
    unittest.main()
