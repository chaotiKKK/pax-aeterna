"""Verify Sector Survival co-op in Windows Shipping and the signed Android APK."""

import argparse
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import re
import shlex
import shutil
import socket
import subprocess
import tempfile
import time
import uuid
from zipfile import ZipFile

from test_crossplay import PACKAGE, sha256


FIRST_SHOP_TICK = 20 * 30
SIMULATION_RULES_VERSION = 2
CURRENT_SIMULATION_RULES_VERSION = 4
SPAWN_TELEGRAPH_CAP = 48
ROLES = {"Host": ("ready", 2), "Client": ("connected", 3)}
STEPS = ("wave", "shop", "purchase", "next_wave", "final")
EVENTS = {"wave": "waveStartEvent", "shop": "shopEvent", "next_wave": "nextWaveEvent"}
BYTE_FIELDS = ("inBytes", "outBytes", "inTotalBytes", "outTotalBytes",
               "peakReportedInBytesPerSecond", "peakReportedOutBytesPerSecond")
RATE_FIELDS = ("observedNetworkSeconds", "averageInBytesPerSecond", "averageOutBytesPerSecond")
UINT = re.compile(r"0|[1-9][0-9]{0,19}", re.ASCII)
SHA = re.compile(r"[0-9a-f]{64}")
VERSION = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")
POWERSHELL = shutil.which("pwsh.exe") or "powershell.exe"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fresh_object(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "Duplicate field in native survival receipt.")
    return result


def integer(receipt, key, *, minimum=0):
    value = receipt.get(key)
    require(type(value) is int and value >= minimum, f"Invalid numeric receipt field {key}.")
    return value


def counter(receipt, key):
    value = receipt.get(key)
    require(isinstance(value, str) and UINT.fullmatch(value) and int(value) < 1 << 64,
            f"Invalid 64-bit native receipt field {key}.")
    return int(value)


def rate(receipt, key, *, positive=False):
    value = receipt.get(key)
    require(type(value) in (int, float) and math.isfinite(value) and value >= 0
            and (not positive or value > 0), f"Invalid network rate or timestamp {key}.")
    return value


def phase_paths(role):
    return {f"{role}.{phase}.json" for phase in (ROLES[role][0], *STEPS)}


def validate_receipts(directory, release_version):
    """Validate ordered shared events and each player's own authoritative purchase."""
    expected_rules = (CURRENT_SIMULATION_RULES_VERSION
                      if tuple(map(int, release_version.split('.'))) >= (0, 7, 4)
                      else SIMULATION_RULES_VERSION)
    results = {}
    for role, (entry, mode) in ROLES.items():
        phases = {}
        ticks, elapsed, spawn_warnings = [], [], []
        player = None
        for phase in (entry, *STEPS):
            filename = f"{role}.{phase}.json"
            phase_path = directory / filename
            require(phase_path.is_file(), f"Missing native proof {filename}.")
            receipt = json.loads(phase_path.read_text(encoding="utf-8"), object_pairs_hook=fresh_object)
            require(isinstance(receipt, dict) and receipt.get("role") == role
                    and receipt.get("phase") == phase and receipt.get("pass") is True
                    and receipt.get("releaseVersion") == release_version,
                    f"Wrong release, role, phase or failure in {filename}.")
            require(integer(receipt, "netMode") == mode and receipt.get("realNetDriver") is True
                    and receipt.get("serverConnection") is (role == "Client"),
                    f"{filename} lacks the real listen-host/connected-client NetDriver.")
            require(integer(receipt, "simulationRulesVersion") == expected_rules,
                    f"{filename} did not observe current survival simulation rules.")
            warning_peak = integer(receipt, "peakSpawnTelegraphs")
            require(warning_peak <= SPAWN_TELEGRAPH_CAP,
                    f"{filename} exceeded the authoritative spawn warning cap.")
            spawn_warnings.append(warning_peak)
            clients = integer(receipt, "clientConnections")
            if role == "Host" and phase in ("wave", "shop", "purchase", "next_wave"):
                require(clients == 1, f"{filename} did not observe exactly one remote player.")
            current = integer(receipt, "playerId", minimum=1)
            require(player is None or player == current, f"{filename} changed the local player ID.")
            player = current
            ticks.append(counter(receipt, "serverTick"))
            elapsed.append(rate(receipt, "elapsedSeconds"))
            for key in EVENTS.values():
                counter(receipt, key)
            phases[phase] = receipt
        # Buying and transitioning out of the shop can share its frozen simulation tick.
        require(ticks == sorted(ticks) and elapsed == sorted(elapsed) and ticks[1] < ticks[2] < ticks[5],
                f"{role} has stale or unordered native phases.")
        require(spawn_warnings == sorted(spawn_warnings) and spawn_warnings[2] > 0,
                f"{role} did not observe spawn warnings before the first shop.")
        require(ticks[2] == ticks[3] == FIRST_SHOP_TICK,
                f"{role} did not play the full first wave before the shop and purchase.")
        for phase, expected in {"wave": (1, 1), "shop": (1, 2), "purchase": (1, 2),
                                "next_wave": (2, 1), "final": (2, 1)}.items():
            receipt = phases[phase]
            require((integer(receipt, "wave"), integer(receipt, "phaseKind")) == expected,
                    f"{role}.{phase} has the wrong authoritative wave/phase.")
        events = {key: counter(phases[phase], key) for phase, key in EVENTS.items()}
        wave, shop, next_wave = events.values()
        require(0 < wave < shop < next_wave, f"{role} has stale or unordered synchronized events.")
        for phase in ("shop", "purchase", "next_wave", "final"):
            receipt = phases[phase]
            expected_events = ("waveStartEvent", "shopEvent") if phase in ("shop", "purchase") else tuple(events)
            require(all(counter(receipt, key) == events[key] for key in expected_events),
                    f"{role}.{phase} changed an authoritative event sequence.")
            require(receipt.get("enemiesObserved") is True and receipt.get("projectilesObserved") is True
                    and receipt.get("ownInputAcknowledged") is True
                    and integer(receipt, "inputSequence", minimum=1) > 0,
                    f"{role}.{phase} missed enemy/projectile replication or owned input ACK.")
        purchase = phases["purchase"]
        paid = {
            "offerId": integer(purchase, "purchaseOfferId", minimum=1),
            "kind": integer(purchase, "purchaseKind"),
            "definitionId": integer(purchase, "purchaseDefinitionId", minimum=1),
            "price": integer(purchase, "purchasePrice", minimum=1),
            "currencyBefore": integer(purchase, "purchaseCurrencyBefore", minimum=1),
            "currencyAfter": integer(purchase, "currency"),
            "quantityBefore": integer(purchase, "purchaseQuantityBefore"),
            "quantityAfter": integer(purchase, "purchaseQuantityAfter", minimum=1),
        }
        require(paid["kind"] in (0, 1) and paid["currencyBefore"] - paid["currencyAfter"] == paid["price"]
                and paid["quantityAfter"] > paid["quantityBefore"],
                f"{role} did not prove a positive-cost purchase and loadout increase.")
        final = phases["final"]
        network = {key: integer(final, key) for key in BYTE_FIELDS}
        network.update({key: rate(final, key, positive=True) for key in RATE_FIELDS})
        require(network["inTotalBytes"] > 0 and network["outTotalBytes"] > 0
                and network["observedNetworkSeconds"] <= elapsed[-1] + .01,
                f"{role} did not measure real network traffic.")
        results[role] = {"playerId": player, "netMode": mode, "events": events,
                         "simulationRulesVersion": expected_rules,
                         "peakSpawnTelegraphs": spawn_warnings[-1],
                         "ownInputSequence": final["inputSequence"], "purchase": paid, "network": network,
                         "serverTicks": {phase: counter(phases[phase], "serverTick") for phase in phases}}
    host, client = results["Host"], results["Client"]
    require(host["playerId"] != client["playerId"]
            and host["purchase"]["offerId"] != client["purchase"]["offerId"],
            "Host and Client must own separate player and purchase offer IDs.")
    require(host["events"] == client["events"], "Host and Client authoritative event sequences differ.")
    return results


def hidden(argv, **kwargs):
    return subprocess.run(argv, creationflags=subprocess.CREATE_NO_WINDOW, check=True, **kwargs)


def text(argv, *, timeout=40):
    return hidden(argv, timeout=timeout, capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


def windows_preflight(out, port, *windows_executables):
    # Reuse the repository process gate and validate local binary/evidence paths.
    script = Path(__file__).with_name("Get-PaxUnrealProcesses.ps1").resolve()
    command = "$ErrorActionPreference='Stop'; . '" + str(script).replace("'", "''") + "'; Get-PaxUnrealProcesses"
    processes = text([POWERSHELL, "-NoProfile", "-Command", command])
    require(not processes.strip(), "Another Unreal/Blender/build process is active.")
    drives = {path.anchor.upper() for path in (out, *windows_executables) if path is not None}
    require(all(re.fullmatch(r"[A-Z]:\\", drive) for drive in drives),
            "Use a local Windows drive for the binaries and crossplay evidence.")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        probe.bind(("127.0.0.1", port))


class AndroidClient:
    def __init__(self, args, out):
        self.args = args
        self.out = out
        self.serial = args.serial
        self.avd = args.avd
        self.package = args.package
        self.files = f"/data/user/0/{self.package}/files"
        self.game = f"{self.files}/UnrealGame/PaxAeterna"
        self.context = self.game + "/UECommandLine.txt"
        self.token = uuid.uuid4().hex
        self.remote = self.files + "/pax-survival-" + self.token
        self.pending = self.context + "." + self.token
        self.owned_flag = False
        self.started = False
        self.remote_created = False
        self.pending_started = False

    def adb(self, *argv, timeout=40, check=True):
        return subprocess.run([str(self.args.adb), "-s", self.serial, *argv],
                              creationflags=subprocess.CREATE_NO_WINDOW, timeout=timeout, check=check,
                              capture_output=True, text=True, encoding="utf-8", errors="replace")

    def identity(self):
        lines = self.adb("emu", "avd", "name").stdout.splitlines()
        require(lines and lines[0].strip() == self.avd, "The expected dedicated Pax AVD is not connected.")

    def headless(self):
        command = ("$ErrorActionPreference='Stop'; Get-CimInstance Win32_Process "
                   "-Filter \"Name='emulator.exe' OR Name='qemu-system-x86_64-headless.exe'\" "
                   "| Select-Object -ExpandProperty CommandLine")
        hosts = text([POWERSHELL, "-NoProfile", "-Command", command]).splitlines()
        port = re.escape(self.serial.removeprefix("emulator-"))
        avd = re.escape(self.avd)
        require(any(re.search(rf'(?<!\S)(?:-avd\s+"?{avd}"?|@{avd})(?!\S)', line)
                    and re.search(rf'(?<!\S)-port\s+"?{port}"?(?!\S)', line)
                    and re.search(r'(?<!\S)-no-window(?!\S)', line) for line in hosts),
                "The dedicated Pax emulator must run with -no-window on the exact selected port.")

    def shell(self, *argv, mutate=False, **options):
        if mutate:
            self.identity()
        return self.adb("shell", shlex.join(argv), **options)

    def protected_storage(self):
        names = self.shell("find", self.files, "-type", "f", "(", "-iname", "*.sav", "-o", "-iname", "*.paxsave",
                           "-o", "-iname", "*profile*.json", "-o", "-iname", "pax-profile-v*.bin*",
                           ")", "-print").stdout.splitlines()
        files = {}
        for name in sorted(names):
            require(name.startswith(self.files + "/") and not name.startswith(self.remote + "/"),
                    f"Unexpected protected save path {name!r}.")
            checksum = self.shell("sha256sum", name).stdout.split(maxsplit=1)[0]
            stamp = self.shell("stat", "-c", "%s:%Y:%i", name).stdout.strip()
            require(SHA.fullmatch(checksum) and re.fullmatch(r"[0-9]+:[0-9]+:[0-9]+", stamp),
                    f"Cannot verify protected Android file {name}.")
            files[name.removeprefix(self.files + "/")] = {"sha256": checksum, "stat": stamp}
        return files

    def package_info(self):
        data = self.shell("dumpsys", "package", self.package).stdout
        owner = re.search(r"(?m)^\s*(?:appId|userId)=(\d+)\s*$", data)
        location = re.search(r"(?m)^\s*dataDir=(/[^\s]+)\s*$", data)
        versions = set(re.findall(r"(?m)^[ \t]*versionName=([^\s]+)", data))
        abi = re.search(r"(?m)^[ \t]*primaryCpuAbi=([^\s]+)", data)
        require(owner and location and location[1].removeprefix("/data/data/") in
                (self.package, "/data/user/0/" + self.package) and len(versions) == 1 and abi,
                "The preinstalled test package or its app identity is unverified.")
        return {"appId": owner[1], "version": versions.pop(), "abi": abi[1]}

    def installed_hash(self):
        paths = self.shell("pm", "path", self.package).stdout.splitlines()
        require(len(paths) == 1 and paths[0].startswith("package:/data/app/") and paths[0].endswith("/base.apk"),
                "The installed app must be one complete APK.")
        checksum = self.shell("sha256sum", paths[0].removeprefix("package:")).stdout.split(maxsplit=1)[0]
        require(SHA.fullmatch(checksum), "Invalid installed APK digest.")
        return checksum

    def configure(self, apk_hash, port):
        owner = self.package_info()
        self.previous_install = owner
        self.before = self.protected_storage()
        require(self.shell("test", "!", "-e", self.context, check=False).returncode == 0,
                "A pre-existing Android UECommandLine override must be retained.")
        require(self.shell("pidof", self.package, check=False).returncode != 0,
                "A pre-existing Android game process must be closed before the test.")
        self.identity()
        result = self.adb("install", "-r", "--no-streaming", "--abi", self.args.android_abi,
                          str(self.args.android_apk), timeout=240)
        require("Success" in result.stdout and self.installed_hash() == apk_hash,
                "The exact APK could not be verified after in-place upgrade.")
        current = self.package_info()
        require(current["appId"] == owner["appId"] and current["version"] == self.args.version
                and current["abi"] == self.args.android_abi and self.protected_storage() == self.before,
                "APK upgrade changed package identity, ABI, version, or protected files.")
        self.install = current
        self.sdk = int(self.shell("getprop", "ro.build.version.sdk").stdout.strip())
        resolve = self.shell("cmd", "package", "resolve-activity", "--brief", self.package).stdout.splitlines()
        require(resolve and resolve[-1].strip().startswith(self.package + "/"),
                "Could not resolve the exact Android game activity.")
        self.activity = resolve[-1].strip()
        self.shell("mkdir", self.remote, mutate=True)
        self.remote_created = True
        self.shell("chown", f"{current['appId']}:{current['appId']}", self.remote, mutate=True)
        self.shell("restorecon", "-R", self.remote, mutate=True)
        commands = ["-AllowSoftwareRendering", *probe_flags("Client", self.remote, address=f"10.0.2.2:{port}"),
                    f"-UserDir={self.remote}/user"]
        local = self.out / "Android-launch-args.txt"
        local.write_text(" ".join(commands) + "\n", encoding="ascii")
        self.flag_hash = sha256(local)
        self.identity()
        self.pending_started = True
        self.adb("push", str(local), self.pending)
        self.shell("chmod", "644", self.pending, mutate=True)
        self.shell("restorecon", self.pending, mutate=True)
        self.owned_flag = True
        self.shell("ln", self.pending, self.context, mutate=True)

    def launch(self):
        self.started = True
        run = self.shell("am", "start", "-W", "-n", self.activity, timeout=90, mutate=True)
        (self.out / "Android-launch.log").write_text(run.stdout + run.stderr, encoding="utf-8")
        require("Status: ok" in run.stdout, "Android did not start the game activity.")
        self.game_pid = self.shell("pidof", self.package).stdout.strip()
        require(re.fullmatch(r"[1-9][0-9]*", self.game_pid), "Could not identify the Android game process.")

    def collect(self):
        remote_files = self.shell("ls", "-1", self.remote).stdout.splitlines()
        # Keep startup diagnostics even if the client never reaches NetDriver
        # connection and cleanup removes this isolated run's remote directory.
        reports = phase_paths("Client") | {"Client.bootstrap.json"}
        for name in reports.intersection(remote_files):
            target = self.out / name
            if not target.exists():
                self.adb("pull", self.remote + "/" + name, str(target))

    def cleanup(self):
        problems = []
        if self.started:
            try:
                if getattr(self, "game_pid", None):
                    log = self.adb("logcat", f"--pid={self.game_pid}", "-d", "-t", "2500", timeout=30)
                    (self.out / "Android-process.log").write_text(log.stdout, encoding="utf-8")
            except (OSError, subprocess.SubprocessError) as error:
                problems.append(str(error))
            finally:
                try:
                    self.shell("am", "force-stop", self.package, timeout=20, mutate=True)
                except (OSError, ValueError, subprocess.SubprocessError) as error:
                    problems.append(str(error))
        if self.owned_flag and self.shell("test", "-e", self.context, check=False).returncode == 0:
            checksum = self.shell("sha256sum", self.context).stdout.split(maxsplit=1)[0]
            if checksum == self.flag_hash:
                self.shell("rm", self.context, mutate=True)
            else:
                problems.append("Android command-line override changed and was preserved.")
        if self.pending_started:
            self.shell("rm", "-f", self.pending, mutate=True)
        if self.remote_created:
            self.shell("rm", "-rf", self.remote, mutate=True)
        if hasattr(self, "before"):
            self.after = self.protected_storage()
            (self.out / "Android-protected-storage.json").write_text(
                json.dumps({"before": self.before, "after": self.after}, indent=2) + "\n", encoding="utf-8")
            require(self.after == self.before, "Android protected save/profile contents or metadata changed.")
        require(not problems, "Android cleanup failed: " + " | ".join(problems))

    def wait_uid(self, expected):
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            try:
                self.identity()
                if self.shell("id", "-u", timeout=5).stdout.strip() == expected:
                    return
            except subprocess.SubprocessError:
                pass
            time.sleep(.3)
        raise ValueError(f"Dedicated AVD did not return to shell UID {expected}.")

    @contextmanager
    def exclusive(self):
        self.identity()
        self.headless()
        lock = Path(tempfile.gettempdir()) / f"PaxSurvivalCrossplay-{self.serial}.lock"
        with lock.open("x", encoding="ascii") as handle:
            handle.write(self.token)
        try:
            original = self.shell("id", "-u").stdout.strip()
            require(original in ("0", "2000"), "Unexpected Android shell UID before crossplay.")
            try:
                if original == "2000":
                    self.identity()
                    self.adb("root")
                    self.adb("wait-for-device")
                    self.wait_uid("0")
                require(self.shell("id", "-u").stdout.strip() == "0", "The owned AVD must support adb root.")
                yield
            finally:
                try:
                    if self.remote_created or self.pending_started or hasattr(self, "before"):
                        self.identity()
                        self.cleanup()
                finally:
                    if original == "2000":
                        self.identity()
                        self.adb("unroot")
                        self.adb("wait-for-device")
                        self.wait_uid(original)
                    self.uid_after = self.shell("id", "-u").stdout.strip()
                    require(self.uid_after == original, "Android shell UID could not be restored.")
                    self.uid_before = original
        finally:
            require(lock.read_text(encoding="ascii") == self.token, "Android lock ownership changed.")
            lock.unlink()


def probe_flags(role, output, *, address=None):
    require(role in ROLES and ((role == "Client") == (address is not None)),
            "The shipping survival client requires an explicit LAN address.")
    flags = [f"-PaxSurvivalLanTest={role}", f"-PaxSurvivalLanTestOutput={output}"]
    if address is not None:
        flags.append(f"-PaxSurvivalLanAddress={address}")
    return flags


def run_windows(exe, role, out, port):
    address = f"127.0.0.1:{port}" if role == "Client" else None
    args = [str(exe), "-RenderOffscreen", "-windowed", "-ResX=1280", "-ResY=720", "-ForceRes",
            "-unattended", "-nosplash", "-nosound", "-nop4", "-MULTIHOME=127.0.0.1", f"-port={port}",
            f"-UserDir={out / ('windows-user-' + role.lower())}", "-ExecCmds=t.IdleWhenNotForeground 0,t.MaxFPS 60",
            "-stdout", f"-abslog={out / (role + '-engine.log')}", *probe_flags(role, out, address=address)]
    with (out / (role + "-process.log")).open("xb") as stream:
        return subprocess.Popen(args, cwd=exe.parent, stdout=stream, stderr=subprocess.STDOUT,
                                creationflags=subprocess.CREATE_NO_WINDOW)


def run_pair(args, out, android):
    processes = []
    start = time.monotonic()
    try:
        host = run_windows(args.windows_exe, "Host", out, args.port)
        processes.append(host)
        while not (out / "Host.ready.json").is_file():
            require(host.poll() is None and time.monotonic() - start < 60, "Windows survival host never became ready.")
            time.sleep(.2)
        if android:
            android.launch()
        else:
            processes.append(run_windows(args.windows_client_exe, "Client", out, args.port))
        while True:
            if android:
                android.collect()
            for role in ROLES:
                final_path = out / f"{role}.final.json"
                if final_path.is_file():
                    final = json.loads(final_path.read_text(encoding="utf-8"), object_pairs_hook=fresh_object)
                    require(isinstance(final, dict), f"Invalid native final receipt: {role}.")
                    require(final.get("pass") is True,
                            f"{role} ended the co-op run early: {final.get('detail', 'no detail')}.")
            if all((out / f"{role}.final.json").is_file() for role in ROLES):
                break
            require(all(process.poll() in (None, 0) for process in processes)
                    and time.monotonic() - start < 180, "Crossplay did not reach both successful final receipts.")
            time.sleep(.35)
        proof = validate_receipts(out, args.version)
        require(all(process.wait(timeout=20) == 0 for process in processes), "A Windows game exited with an error.")
        return proof
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=20)


def apk_preflight(args):
    aapt = args.aapt
    if aapt is None:
        tools = args.adb.parent.parent / "build-tools"
        candidates = [path for path in tools.glob("*/aapt.exe") if VERSION.fullmatch(path.parent.name)]
        require(candidates, "Supply the Android build-tools aapt executable.")
        aapt = max(candidates, key=lambda path: tuple(map(int, path.parent.name.split("."))))
    badging = text([str(aapt), "dump", "badging", str(args.android_apk)])
    identity = re.search(r"(?m)^package: name='([^']+)'.* versionName='([^']+)'", badging)
    require(identity and identity.groups() == (args.package, args.version), "APK package/version does not match.")
    with ZipFile(args.android_apk) as archive:
        require(all(f"lib/{abi}/libUnreal.so" in archive.namelist() for abi in ("arm64-v8a", "x86_64")),
                "The tested Android artifact must include both universal ABI payloads.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows-exe", type=Path, required=True)
    clients = parser.add_mutually_exclusive_group(required=True)
    clients.add_argument("--android-apk", type=Path)
    clients.add_argument("--windows-client-exe", type=Path)
    parser.add_argument("--adb", type=Path)
    parser.add_argument("--aapt", type=Path)
    parser.add_argument("--serial", default="emulator-5576")
    parser.add_argument("--avd", default="pax-aeterna-crossplay-api36")
    parser.add_argument("--package")
    parser.add_argument("--android-abi", choices=("arm64-v8a", "x86_64"), default="x86_64")
    parser.add_argument("--version", default="0.6.9")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--port", type=int, default=17885)
    args = parser.parse_args()
    try:
        require(os.name == "nt" and 1024 <= args.port <= 65535 and VERSION.fullmatch(args.version),
                "Use Windows, a release version and an unprivileged UDP port.")
        for field in ("windows_exe", "android_apk", "windows_client_exe", "adb", "aapt"):
            value = getattr(args, field)
            if value:
                setattr(args, field, value.resolve(strict=True))
        for exe in (args.windows_exe, args.windows_client_exe):
            if exe:
                require(exe.name.casefold() == "paxaeterna-win64-shipping.exe", "Use the actual Windows Shipping executable.")
        out = args.output.resolve()
        require(not out.exists(), "Use a fresh crossplay evidence directory.")
        windows_preflight(out, args.port, args.windows_exe, args.windows_client_exe)
        host_hash = sha256(args.windows_exe)
        result = {"schema": 1, "profile": "pax-sector-survival-crossplay", "pass": True,
                  "releaseVersion": args.version, "windowsExecutableSha256": host_hash, "udpPort": args.port}
        if args.android_apk:
            require(args.adb and args.package and PACKAGE.fullmatch(args.package)
                    and re.fullmatch(r"emulator-[0-9]+", args.serial)
                    and re.fullmatch(r"pax-aeterna-crossplay-[A-Za-z0-9_-]+", args.avd),
                    "Android requires a dedicated Pax emulator, ADB and the exact package ID.")
            apk_preflight(args)
            apk_hash = sha256(args.android_apk)
            out.mkdir(parents=True)
            android = AndroidClient(args, out)
            with android.exclusive():
                android.configure(apk_hash, args.port)
                # The in-place APK check is separated from the two live net drivers.
                require(sha256(args.android_apk) == apk_hash, "The APK changed before the live test.")
                result["roles"] = run_pair(args, out, android)
                require(android.installed_hash() == apk_hash, "The installed APK changed during the live test.")
            result.update(pair="Windows-Android", androidApkSha256=apk_hash, androidAbi=android.install["abi"],
                          package=args.package, avd=args.avd, serial=args.serial, androidSdk=android.sdk,
                          androidUidBefore=android.uid_before, androidUidAfter=android.uid_after,
                          androidPreviousVersion=android.previous_install["version"],
                          androidAppIdBefore=android.previous_install["appId"], androidAppIdAfter=android.install["appId"],
                          androidProtectedFilesUnchanged=android.before == android.after)
        else:
            client_hash = sha256(args.windows_client_exe)
            out.mkdir(parents=True)
            result.update(pair="Windows-Windows", windowsClientExecutableSha256=client_hash,
                          roles=run_pair(args, out, None))
            require(sha256(args.windows_client_exe) == client_hash, "The Windows client changed during the test.")
        require(sha256(args.windows_exe) == host_hash, "The Windows host changed during the test.")
        with (out / "survival-crossplay.json").open("x", encoding="utf-8") as report:
            json.dump(result, report, indent=2)
            report.write("\n")
        print(out / "survival-crossplay.json")
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"Sector Survival crossplay failed: {error}\n")


if __name__ == "__main__":
    main()
