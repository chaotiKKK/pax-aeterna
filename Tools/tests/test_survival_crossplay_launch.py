"""Command-line regression tests for the shipping Sector Survival LAN bootstrap."""

from fnmatch import fnmatch
from pathlib import Path, PureWindowsPath
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, call, patch, sentinel

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import test_survival_crossplay as crossplay


class SurvivalCrossplayLaunchTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.output = Path(directory.name)

    def test_windows_preflight_accepts_local_paths_and_probes_exclusive_udp_bind(self):
        out = PureWindowsPath(r"C:\PaxAeterna\Saved\Crossplay")
        host = PureWindowsPath(r"C:\Build\PaxAeterna-Win64-Shipping.exe")
        client = PureWindowsPath(r"D:\Build\PaxAeterna-Win64-Shipping.exe")
        with patch.object(crossplay, "text", return_value=""), \
                patch.object(crossplay.socket, "SO_EXCLUSIVEADDRUSE", sentinel.exclusive, create=True), \
                patch.object(crossplay.socket, "socket") as udp:
            crossplay.windows_preflight(out, 17885, host, client)
        udp.assert_called_once_with(crossplay.socket.AF_INET, crossplay.socket.SOCK_DGRAM)
        probe = udp.return_value.__enter__.return_value
        self.assertEqual(probe.method_calls, [
            call.setsockopt(crossplay.socket.SOL_SOCKET, sentinel.exclusive, 1),
            call.bind(("127.0.0.1", 17885)),
        ])

    def test_windows_preflight_rejects_unc_before_udp_access(self):
        out = PureWindowsPath(r"C:\PaxAeterna\Saved\Crossplay")
        host = PureWindowsPath(r"C:\Build\PaxAeterna-Win64-Shipping.exe")
        client = PureWindowsPath(r"D:\Build\PaxAeterna-Win64-Shipping.exe")
        unc = PureWindowsPath(r"\\unavailable\share\Crossplay")
        with patch.object(crossplay, "text", return_value=""), \
                patch.object(crossplay.socket, "socket") as udp:
            for role, paths in (
                ("evidence", (unc, host, client)),
                ("host", (out, unc, client)),
                ("client", (out, host, unc)),
            ):
                with self.subTest(role=role), self.assertRaisesRegex(ValueError, "local Windows drive"):
                    output, host_exe, client_exe = paths
                    crossplay.windows_preflight(output, 17885, host_exe, client_exe)
        udp.assert_not_called()

    def test_actual_windows_commands_use_role_flags_and_explicit_client_address(self):
        exe = self.output / "PaxAeterna-Win64-Shipping.exe"
        with patch.object(crossplay.subprocess, "CREATE_NO_WINDOW", 0, create=True), \
                patch.object(crossplay.subprocess, "Popen") as spawn:
            crossplay.run_windows(exe, "Host", self.output, 17885)
            crossplay.run_windows(exe, "Client", self.output, 17885)

        host, client = (call.args[0] for call in spawn.call_args_list)
        self.assertIn("-PaxSurvivalLanTest=Host", host)
        self.assertIn("-port=17885", host)
        self.assertFalse(any(arg.startswith("-PaxSurvivalLanAddress=") for arg in host))
        self.assertIn("-PaxSurvivalLanTest=Client", client)
        self.assertIn("-PaxSurvivalLanAddress=127.0.0.1:17885", client)
        for arguments in (host, client):
            self.assertTrue(all(arg.startswith("-") for arg in arguments[1:]))
            self.assertIn("-RenderOffscreen", arguments)
        self.assertTrue(all(call.kwargs["cwd"] == exe.parent for call in spawn.call_args_list))

    def test_android_configuration_writes_explicit_emulator_host_address(self):
        args = SimpleNamespace(serial="emulator-5576", avd="pax-aeterna-crossplay-api36",
                               package="com.example.pax", version="0.6.9", android_abi="x86_64",
                               android_apk=self.output / "survival.apk")
        client = crossplay.AndroidClient(args, self.output)
        client.identity = Mock()
        client.package_info = Mock(side_effect=[
            {"appId": "10123", "version": "0.6.8", "abi": "x86_64"},
            {"appId": "10123", "version": "0.6.9", "abi": "x86_64"},
        ])
        client.protected_storage = Mock(return_value={})
        client.installed_hash = Mock(return_value="b" * 64)
        client.adb = Mock(return_value=SimpleNamespace(stdout="Success\n"))

        def shell(*argv, **_kwargs):
            if argv[0] == "pidof":
                return SimpleNamespace(returncode=1, stdout="")
            if argv[0] == "getprop":
                return SimpleNamespace(returncode=0, stdout="36\n")
            if argv[0] == "cmd":
                return SimpleNamespace(returncode=0, stdout=f"{args.package}/.GameActivity\n")
            return SimpleNamespace(returncode=0, stdout="")

        client.shell = Mock(side_effect=shell)
        client.configure("b" * 64, 17791)
        launch_file = self.output / "Android-launch-args.txt"
        launch = launch_file.read_text(encoding="ascii").split()
        self.assertIn("-PaxSurvivalLanTest=Client", launch)
        self.assertIn("-PaxSurvivalLanAddress=10.0.2.2:17791", launch)
        self.assertTrue(all(arg.startswith("-") for arg in launch))
        client.adb.assert_any_call("push", str(launch_file), client.pending)
        self.assertEqual(client.flag_hash, crossplay.sha256(launch_file))

    def test_protected_android_storage_includes_binary_profile_and_quarantine(self):
        args = SimpleNamespace(serial="emulator-5576", avd="pax-aeterna-crossplay-api36",
                               package="com.example.pax")
        client = crossplay.AndroidClient(args, self.output)
        paths = ["Saved/Profiles/pax-profile-v1.bin", "Saved/Profiles/pax-profile-v1.bin.invalid-123",
                 "Saved/SaveGames/slot-1.paxsave", "Saved/Config/Android/GameUserSettings.ini"]

        def shell(*argv):
            if argv[0] == "find":
                globs = [argv[i + 1] for i, arg in enumerate(argv) if arg == "-iname"]
                return SimpleNamespace(stdout="\n".join(f"{client.files}/{path}" for path in paths
                                         if any(fnmatch(path.rsplit("/", 1)[-1], glob) for glob in globs)))
            if argv[0] == "sha256sum":
                return SimpleNamespace(stdout=f"{'a' * 64}  {argv[1]}\n")
            return SimpleNamespace(stdout="124:1000:203\n")

        client.shell = Mock(side_effect=shell)
        self.assertEqual(set(client.protected_storage()), set(paths[:3]))


if __name__ == "__main__":
    unittest.main()
