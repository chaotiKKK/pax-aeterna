"""Exercise a Win64 Shipping host and the actual Android release APK on an isolated AVD."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import subprocess
import time
import uuid

_ADB_ROOT_RESTORE = None


def start_adb_root(adb, shell):
    """Root the dedicated test AVD and remember its original shell identity."""
    global _ADB_ROOT_RESTORE
    original_uid = shell("id", "-u").stdout.strip()
    if original_uid not in ("0", "2000"):
        raise RuntimeError(f"Unexpected Android shell UID before crossplay: {original_uid}.")
    if original_uid == "2000":
        # Register cleanup before asking adbd to restart, so even a partial
        # root transition is restored by run_with_adb_cleanup's finally block.
        _ADB_ROOT_RESTORE = (adb, shell, original_uid)
        adb("root")
        adb("wait-for-device")
    if shell("id", "-u").stdout.strip() != "0":
        raise RuntimeError("Use a Google APIs development image that allows adb root.")
    return original_uid


def _restore_adb_root():
    global _ADB_ROOT_RESTORE
    pending = _ADB_ROOT_RESTORE
    if pending is None:
        return
    adb, shell, original_uid = pending
    adb("unroot")
    adb("wait-for-device")
    restored_uid = shell("id", "-u").stdout.strip()
    if restored_uid != original_uid:
        raise RuntimeError(f"Android shell UID did not return to {original_uid} after crossplay.")
    _ADB_ROOT_RESTORE = None


def run_with_adb_cleanup(operation):
    """Run a crossplay operation and restore any ADB root transition afterward."""
    try:
        return operation()
    finally:
        _restore_adb_root()


PHASE = re.compile(r"^(Host|Client)\.[a-z_]+\.json$")
PACKAGE = re.compile(r"^[A-Za-z][A-Za-z0-9_]*(\.[A-Za-z][A-Za-z0-9_]*){2,}$")
PROTOCOL_ARGS = ["-PaxLanTestPhysical", "-PaxLanTestCombatFeedback", "-PaxLanTestTimeout=300"]
PROFILE = "PhysicalWorld1/CombatFeedback1"
SALVAGE_FORMAT = 7
FLEET_ROUTE_FORMAT = 8
FREE_TRAVEL_FORMAT = 9
RANGE_TACTICS_FORMAT = 10
ESCORT_FORMAT = 11
CURRENT_CAMPAIGN_FORMAT = 14
FOG_CAMPAIGN_FORMAT = 15
CURRENT_CAMPAIGN_FORMATS = (CURRENT_CAMPAIGN_FORMAT, FOG_CAMPAIGN_FORMAT)
CURRENT_CAMPAIGN_FIELDS = ("combatBalanceVersion", "frontierSectorVersion", "freePortVersion")
SALVAGE_PHASES = (
    "Host.salvage_claimed", "Client.salvage_claimed", "Client.salvage_rejected",
    "Host.salvage_restored", "Client.salvage_restored",
)
FLEET_ROUTE_PHASES = (
    "Host.route_queued", "Client.route_queued", "Host.route_in_flight",
    "Host.route_loaded", "Client.route_loaded", "Client.route_stale_rejected",
    "Host.route_completed", "Client.route_completed",
)
FREE_TRAVEL_PHASES = (
    "Host.free_travel_departed",
    "Host.free_travel_loaded", "Client.free_travel_loaded",
    "Host.free_travel_arrived", "Client.free_travel_arrived",
)
RANGE_TACTICS_PHASES = ("Host.salvage_ready", "Client.keep_range_rejected")
ESCORT_PHASES = ("escort_ready", "escort_assigned", "escort_restored", "escort_overridden")


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def verify_installed_apk(shell, package, expected_hash):
    paths = shell("pm", "path", package).stdout.strip().splitlines()
    if len(paths) != 1 or not paths[0].startswith("package:/") or not paths[0].endswith("/base.apk"):
        raise RuntimeError("The dedicated emulator must report one installed base APK for the tested package.")
    result = shell("sha256sum", paths[0].removeprefix("package:"), timeout=90).stdout.split()
    if not result or result[0] != expected_hash:
        raise RuntimeError("The APK installed on the emulator does not match the tested release file.")
    return result[0]


def read_receipt(directory, name):
    return json.loads((directory / (name + ".json")).read_text(encoding="utf-8"))


def receipt_uint(receipt, key):
    value = receipt[key]
    if not isinstance(value, str) or not re.fullmatch(r"0|[1-9][0-9]{0,19}", value) or int(value) >= 2**64:
        raise ValueError(f"Invalid snapshot {key} in {receipt['role']}.{receipt['phase']}.")
    return int(value)


def validate_movement_profile(receipt, format_version, name):
    if format_version == FLEET_ROUTE_FORMAT and receipt["fleetRoutingVersion"] != 1:
        raise ValueError(f"Receipt lacks the fleet routes profile: {name}.")
    if format_version in (FREE_TRAVEL_FORMAT, RANGE_TACTICS_FORMAT, ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        if (receipt.get("freeTravelVersion"), receipt.get("fleetRoutingVersion")) != (1, 0):
            raise ValueError(f"Receipt lacks the direct free travel profile: {name}.")
        range_tactics = receipt.get("rangeTacticsVersion", 0)
        if type(range_tactics) is not int or range_tactics != int(format_version >= RANGE_TACTICS_FORMAT):
            raise ValueError(f"Receipt has the wrong range tactics profile: {name}.")
    if format_version in (ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        escort = receipt.get("escortVersion")
        if type(escort) is not int or escort != 1:
            raise ValueError(f"Receipt has the wrong escort profile: {name}.")
    if format_version in CURRENT_CAMPAIGN_FORMATS:
        if type(receipt.get("domainFormatVersion")) is not int or receipt["domainFormatVersion"] != format_version:
            raise ValueError(f"Receipt lacks serialized campaign format {format_version}: {name}.")
        for field in CURRENT_CAMPAIGN_FIELDS:
            version = receipt.get(field)
            if type(version) is not int or version != 1:
                raise ValueError(f"Receipt lacks {field}=1: {name}.")


def read_paused_receipts(directory, phases, format_version):
    receipts = {name: read_receipt(directory, name) for name in phases}
    for name, receipt in receipts.items():
        role, phase = name.split(".")
        if (receipt["role"], receipt["phase"], receipt["empire"], receipt["combatFeedbackVersion"],
                receipt["domainFormatVersion"], receipt["domainRulesVersion"], receipt["researchPacingVersion"],
                receipt["salvageVersion"]) != (role, phase, int(role == "Client"), 1, format_version, 2, 1, 1):
            raise ValueError(f"Unexpected receipt identity or profile: {name}.")
        validate_movement_profile(receipt, format_version, name)
        if receipt["pass"] is not True or receipt["paused"] is not True:
            raise ValueError(f"Receipt must pass on a paused campaign: {name}.")
    return receipts


def validate_salvage_receipts(directory, format_version=SALVAGE_FORMAT):
    receipts = read_paused_receipts(directory, SALVAGE_PHASES, format_version)
    snapshots = {(receipt_uint(receipt, "tick"), receipt_uint(receipt, "hash")) for receipt in receipts.values()}
    if len(snapshots) != 1:
        raise ValueError("Salvage claim, rejected retry and restore must share exactly one tick and hash.")
    if "bereits geborgen" not in receipts["Client.salvage_rejected"]["detail"]:
        raise ValueError("Client salvage retry did not receive the expected authority rejection.")
    for role in ("Host", "Client"):
        before = receipts[role + ".salvage_claimed"]
        after = receipts[role + ".salvage_restored"]
        if receipt_uint(after, "replaced") <= receipt_uint(before, "replaced"):
            raise ValueError(f"{role} salvage restore did not advance the campaign generation.")
    tick, state_hash = snapshots.pop()
    return {"tick": str(tick), "hash": str(state_hash), "payout": "Materials",
            "retryRejected": True, "restored": True}


def validate_route_receipts(directory):
    receipts = read_paused_receipts(directory, FLEET_ROUTE_PHASES, FLEET_ROUTE_FORMAT)
    keys = ("tick", "hash", "campaignGeneration")
    snapshots = {name: tuple(receipt_uint(receipt, key) for key in keys) for name, receipt in receipts.items()}
    queued = snapshots["Host.route_queued"]
    flight = snapshots["Host.route_in_flight"]
    loaded = snapshots["Host.route_loaded"]
    completed = snapshots["Host.route_completed"]
    for name, expected in (("Client.route_queued", queued), ("Client.route_loaded", loaded),
                           ("Client.route_stale_rejected", loaded), ("Client.route_completed", completed)):
        if snapshots[name] != expected:
            raise ValueError(f"Fleet route tick, hash or generation diverged: {name}.")
    if queued[0] >= flight[0] or queued[2] != flight[2] or flight[:2] != loaded[:2] or flight[2] >= loaded[2]:
        raise ValueError("Fleet route reload must preserve the in-flight tick and hash in a newer generation.")
    if completed[0] <= loaded[0] or completed[2] != loaded[2]:
        raise ValueError("Fleet route completion must advance the restored campaign.")
    if "früheren Spielstand" not in receipts["Client.route_stale_rejected"]["detail"]:
        raise ValueError("The stale fleet route did not receive the expected authority rejection.")
    return {
        "queued": dict(zip(keys, map(str, queued))),
        "loaded": dict(zip(keys, map(str, loaded))),
        "completed": dict(zip(keys, map(str, completed))),
        "staleRejected": True,
    }


def validate_free_travel_receipts(directory, format_version=FREE_TRAVEL_FORMAT):
    receipts = read_paused_receipts(directory, FREE_TRAVEL_PHASES, format_version)
    before = receipts["Host.free_travel_departed"]
    ship_ids = before["freeTravelShipIds"]
    destination = before["freeTravelDestinationSystemId"]
    if (not isinstance(ship_ids, list) or len(ship_ids) != 2
            or any(type(ship_id) is not int or ship_id <= 0 for ship_id in ship_ids)
            or ship_ids[0] == ship_ids[1]):
        raise ValueError("Direct free travel requires two distinct ship IDs.")
    if type(destination) is not int or destination <= 0:
        raise ValueError("Invalid direct free travel destination.")
    keys = ("tick", "hash", "campaignGeneration")
    snapshots = {}
    for name, receipt in receipts.items():
        if receipt["freeTravelShipIds"] != ship_ids or receipt["freeTravelDestinationSystemId"] != destination:
            raise ValueError(f"Direct free travel ship IDs or destination diverged: {name}.")
        fuel = receipt["freeTravelFuel"]
        if fuel != [0, 0] or any(type(value) is not int for value in fuel):
            raise ValueError(f"Both ships must have zero fuel: {name}.")
        times = receipt["freeTravelTransitTicks"]
        arrived = name.endswith("_arrived")
        if (not isinstance(times, list) or len(times) != 2
                or any(type(ticks) is not int or (ticks != 0 if arrived else ticks <= 0) for ticks in times)):
            raise ValueError(f"Invalid direct free travel transit status: {name}.")
        if not arrived and times != before["freeTravelTransitTicks"]:
            raise ValueError(f"Direct free travel reload changed the remaining transit: {name}.")
        snapshots[name] = tuple(receipt_uint(receipt, key) for key in keys)

    departed = snapshots["Host.free_travel_departed"]
    loaded = snapshots["Host.free_travel_loaded"]
    arrived = snapshots["Host.free_travel_arrived"]
    for name, expected in (("Client.free_travel_loaded", loaded), ("Client.free_travel_arrived", arrived)):
        if snapshots[name] != expected:
            raise ValueError(f"Direct free travel tick, hash or generation diverged: {name}.")
    if departed[:2] != loaded[:2] or departed[2] >= loaded[2]:
        raise ValueError("Direct free travel reload must preserve tick and hash in a newer generation.")
    if arrived[0] < loaded[0] + max(before["freeTravelTransitTicks"]) or arrived[2] != loaded[2]:
        raise ValueError("Direct free travel arrival must follow the restored flight in the same generation.")
    return {"shipIds": ship_ids, "destinationSystemId": destination,
            "loaded": dict(zip(keys, map(str, loaded))), "arrived": dict(zip(keys, map(str, arrived)))}


def validate_range_tactics_receipts(directory, format_version=RANGE_TACTICS_FORMAT):
    receipts = read_paused_receipts(directory, RANGE_TACTICS_PHASES, format_version)
    host, client = (receipts[name] for name in RANGE_TACTICS_PHASES)
    keys = ("tick", "hash", "campaignGeneration")
    snapshot = tuple(receipt_uint(host, key) for key in keys)
    if snapshot != tuple(receipt_uint(client, key) for key in keys):
        raise ValueError("The rejected KeepRange command did not preserve the paused host state.")
    if "keinem laufenden Gefecht" not in client["detail"]:
        raise ValueError("KeepRange did not receive the authority's live-battle restriction.")
    return dict(zip(keys, map(str, snapshot)), outsideBattleRejected=True)


def validate_escort_receipts(directory, format_version=ESCORT_FORMAT):
    if format_version not in (ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        raise ValueError(f"Unsupported escort receipt format: {format_version}.")
    names = tuple(f"{role}.{phase}" for phase in ESCORT_PHASES for role in ("Host", "Client"))
    cease_name = "Client.escort_cease_rejected"
    receipts = read_paused_receipts(directory, (*names, cease_name), format_version)
    keys = ("tick", "hash", "campaignGeneration")
    assignment_keys = ("escortShipId", "escortProtectedShipId", "escortBattleId")
    position_keys = ("escortMoveTarget", "protectedMoveTarget")

    def snapshot(receipt):
        return tuple(receipt_uint(receipt, key) for key in keys)

    def assignment(receipt):
        ids = tuple(receipt[key] for key in assignment_keys)
        if any(type(value) is not int or not 0 < value < 10**9 for value in ids) or ids[0] == ids[1]:
            raise ValueError("An escort receipt needs distinct ships in a real battle.")
        return ids

    def ship_state(receipt):
        positions = tuple(receipt[key] for key in position_keys)
        if any(not isinstance(point, list) or len(point) != 2
               or any(type(axis) is not int or abs(axis) > 12000 for axis in point) for point in positions):
            raise ValueError("Invalid escort movement coordinates.")
        values = receipt["escortCurrentTarget"], receipt["escortProtectionPercent"]
        if any(type(value) is not int for value in values) or type(receipt["escortManualMove"]) is not bool:
            raise ValueError("Invalid escort assignment, cover or movement flags.")
        return (*values, receipt["escortManualMove"], *positions)

    basis = assignment(receipts["Host.escort_ready"])
    snapshots = {}
    states = {}
    for phase in ESCORT_PHASES:
        host, client = (receipts[f"{role}.{phase}"] for role in ("Host", "Client"))
        if assignment(host) != basis or assignment(client) != basis:
            raise ValueError(f"Escort fixture identity changed: {phase}.")
        if snapshot(host) != snapshot(client) or ship_state(host) != ship_state(client):
            raise ValueError(f"Escort receipt disagrees with the authority: {phase}.")
        snapshots[phase], states[phase] = snapshot(host), ship_state(host)
    ready, applied, restored, moved = (snapshots[phase] for phase in ESCORT_PHASES)
    if len({ready[0], applied[0], restored[0], moved[0]}) != 1 or ready[1] == applied[1] or applied[1] == moved[1]:
        raise ValueError("The two actual escort commands must change the paused snapshot once each.")
    if ready[2] == 0 or applied[2] != ready[2] or restored[:2] != applied[:2] or restored[2] <= applied[2] or moved[2] != restored[2]:
        raise ValueError("The active escort must save and restore unchanged in a newer campaign generation.")
    pre, bound, loaded, override = (states[phase] for phase in ESCORT_PHASES)
    cease = receipts[cease_name]
    if (assignment(cease) != basis or snapshot(cease) != moved or ship_state(cease) != override
            or "keinen Angriff aus" not in cease["detail"]):
        raise ValueError("The cease-assault RPC must leave the restored individual movement unchanged.")
    if (pre[:2] != (0, 0) or bound[:3] != (basis[1], 25, False) or loaded != bound
            or override[:3] != (0, 0, True) or override[3] == bound[3] or override[4] != bound[4]):
        raise ValueError("Escort assignment or single-ship movement override is incorrect.")
    return {
        "shipId": basis[0], "protectedShipId": basis[1], "battleId": basis[2],
        "assigned": dict(zip(keys, map(str, applied))),
        "restored": dict(zip(keys, map(str, restored))),
        "overridden": dict(zip(keys, map(str, moved))),
        "protectionPercent": bound[1],
        "ceaseWithoutAssaultRejected": True,
    }


def validate_receipts(directory, format_version):
    for role in ("Host", "Client"):
        receipt = read_receipt(directory, role + ".final")
        if receipt["pass"] is not True or (
                receipt["role"], receipt["combatFeedbackVersion"],
                receipt["domainFormatVersion"], receipt["domainRulesVersion"]) != (role, 1, format_version, 2):
            raise ValueError(f"Failed physical campaign and feedback contract for {role}.")
        if format_version >= 6 and receipt["researchPacingVersion"] != 1:
            raise ValueError(f"{role} did not use the current release's research rules.")
        if format_version >= SALVAGE_FORMAT and receipt["salvageVersion"] != 1:
            raise ValueError(f"{role} did not use the salvage rules.")
        if format_version in CURRENT_CAMPAIGN_FORMATS and (receipt["phase"], receipt["empire"]) != ("final", int(role == "Client")):
            raise ValueError(f"Unexpected final receipt identity for {role}.")
        validate_movement_profile(receipt, format_version, role + ".final")
    for first, second in (("Host.connected", "Client.connected"), ("Host.pause_verified", "Client.pause_synced")):
        if format_version in CURRENT_CAMPAIGN_FORMATS:
            paused = read_paused_receipts(directory, (first, second), format_version)
            left, right = paused[first], paused[second]
        else:
            left, right = (read_receipt(directory, name) for name in (first, second))
        if (left["tick"], left["hash"]) != (right["tick"], right["hash"]):
            raise ValueError(f"Snapshot mismatch for {first} and {second}.")
    if format_version >= SALVAGE_FORMAT:
        return validate_salvage_receipts(directory, format_version)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--adb", type=Path, required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--package", required=True)
    parser.add_argument("--windows-exe", type=Path, required=True)
    parser.add_argument("--android-apk", type=Path, required=True)
    parser.add_argument("--android-abi", choices=("arm64-v8a", "x86_64"))
    parser.add_argument("--android-software-rendering", action="store_true",
                        help="Allow the emulator's software Vulkan device.")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--port", type=int, default=17884)
    profiles = parser.add_mutually_exclusive_group()
    profiles.add_argument("--legacy-profile", action="store_true", help="Smoke test an older format-5 test driver.")
    profiles.add_argument("--salvage", action="store_true", help="Require format 7 and claim/retry/restore receipts.")
    profiles.add_argument("--fleet-routes", action="store_true", help="Require format 8 and salvage and fleet route receipts.")
    profiles.add_argument("--free-travel", action="store_true", help="Require format 9 and receipts for direct group travel and salvage.")
    profiles.add_argument("--range-tactics", action="store_true", help="Require format 10, direct travel, salvage and a real KeepRange RPC response.")
    profiles.add_argument("--escort", action="store_true", help="Require format 11 and positive escort RPC, save/load and individual movement receipts.")
    profiles.add_argument("--current-campaign", action="store_true",
                          help="Require the historical pre-fog format 14 with all campaign and escort proof phases.")
    profiles.add_argument("--fog-of-war-campaign", action="store_true",
                          help="Require current format 15 with fog of war and all campaign and escort proof phases.")
    args = parser.parse_args()
    if args.fog_of_war_campaign:
        args.current_campaign = True
    package = args.package
    if not re.fullmatch(r"emulator-\d+", args.serial) or not PACKAGE.fullmatch(package):
        parser.error("Use an isolated, root-capable Android development emulator and an app package ID.")
    if not 1024 <= args.port <= 65535:
        parser.error("Use an unprivileged UDP port.")
    windows = args.windows_exe.resolve(strict=True)
    android = args.android_apk.resolve(strict=True)
    out = args.output.resolve()
    out.mkdir(parents=True)
    windows_hash = sha256(windows)
    apk_hash = sha256(android)
    protocol = PROTOCOL_ARGS if args.legacy_profile else [*PROTOCOL_ARGS, "-PaxLanTestReleaseProfile"]
    format_version = 5 if args.legacy_profile else 6
    escort = args.escort or args.current_campaign
    range_tactics = args.range_tactics or escort
    free_travel = args.free_travel or range_tactics
    if args.salvage or args.fleet_routes or free_travel:
        protocol.append("-PaxLanTestSalvage")
        format_version = SALVAGE_FORMAT
    if args.fleet_routes:
        protocol.append("-PaxLanTestFleetRoutes")
        format_version = FLEET_ROUTE_FORMAT
    if free_travel:
        protocol.append("-PaxLanTestFreeTravel")
        format_version = FREE_TRAVEL_FORMAT
    if range_tactics:
        protocol.append("-PaxLanTestRangeTactics")
        format_version = RANGE_TACTICS_FORMAT
    if escort:
        protocol.append("-PaxLanTestEscort")
        format_version = ESCORT_FORMAT
    if args.current_campaign:
        protocol.append("-PaxLanTestCurrentCampaign")
        format_version = FOG_CAMPAIGN_FORMAT if args.fog_of_war_campaign else CURRENT_CAMPAIGN_FORMAT

    def adb(*command, check=True, timeout=40):
        return subprocess.run(
            [str(args.adb), "-s", args.serial, *command],
            check=check, timeout=timeout, capture_output=True, text=True, encoding="utf-8", errors="replace",
        )

    def shell(*command, **options):
        return adb("shell", shlex.join(command), **options)

    avd = adb("emu", "avd", "name").stdout.splitlines()[0].strip()
    if not avd.startswith("pax-aeterna-crossplay-"):
        raise RuntimeError("This test requires a dedicated Pax Aeterna AVD.")
    start_adb_root(adb, shell)
    install_args = ["install", "-r", "--no-streaming"]
    if args.android_abi:
        install_args += ["--abi", args.android_abi]
    install = adb(*install_args, str(android), timeout=240)
    if "Success" not in install.stdout:
        raise RuntimeError(install.stdout + install.stderr)
    receipt = shell("dumpsys", "package", package).stdout
    owner = re.search(r"\b(?:appId|userId)=(\d+)\b", receipt)
    location = re.search(r"\bdataDir=(/[A-Za-z0-9/_.-]+)", receipt)
    abi = re.search(r"\bprimaryCpuAbi=([A-Za-z0-9_-]+)", receipt)
    if not owner or not location:
        raise RuntimeError("The APK package or its Android app directory could not be verified.")
    if not abi or (args.android_abi and abi[1] != args.android_abi):
        raise RuntimeError("The installed Android package did not use the expected ABI.")
    if format_version >= SALVAGE_FORMAT:
        versions = set(re.findall(r"(?m)^[ \t]*versionName=(\d+\.\d+\.\d+)[ \t]*\r?$", receipt))
        if len(versions) != 1:
            raise RuntimeError("The installed APK must report one semantic release version.")
        release_version = versions.pop()
    if args.current_campaign:
        installed_apk_hash = verify_installed_apk(shell, package, apk_hash)
    android_sdk = int(shell("getprop", "ro.build.version.sdk").stdout.strip())
    uid = owner[1]
    files = location[1] + "/files"
    root = files + "/UnrealGame/PaxAeterna"
    remote = files + "/pax-lan-" + uuid.uuid4().hex
    shell("mkdir", "-p", root, remote)
    shell("chown", uid + ":" + uid, files, files + "/UnrealGame", root, remote)
    shell("restorecon", "-RF", root, remote)
    resolve = shell("cmd", "package", "resolve-activity", "--brief", package).stdout.splitlines()[-1].strip()
    if not resolve.startswith(package + "/"):
        raise RuntimeError("Did not resolve the installed game's launcher activity.")

    context_file = root + "/UECommandLine.txt"
    if shell("test", "-e", context_file, check=False).returncode == 0:
        raise RuntimeError("The dedicated emulator has an existing command-line override.")
    local_commands = out / "Android-launch-args.txt"
    android_renderer = ["-AllowSoftwareRendering"] if args.android_software_rendering else []
    local_commands.write_text(
        " ".join([*protocol, *android_renderer, "-PaxLanTest=Client", f"-PaxLanTestOutput={remote}",
                  f"-PaxLanTestAddress=10.0.2.2:{args.port}"]) + "\n", encoding="ascii",
    )

    def send(source, target):
        tmp = target + ".adb-tmp"
        adb("push", str(source), tmp)
        shell("chmod", "644", tmp)
        shell("mv", tmp, target)
        shell("restorecon", target)

    windows_args = [
        str(windows), "-RenderOffscreen", "-windowed", "-ResX=1280", "-ResY=720",
        "-ForceRes", "-unattended", "-nosplash", "-nosound", "-nop4",
        "-MULTIHOME=127.0.0.1", f"-port={args.port}", f"-UserDir={out / 'windows-user'}",
        "-ExecCmds=t.IdleWhenNotForeground 0,t.MaxFPS 60",
        "-stdout", f"-abslog={out / 'Windows-engine.log'}",
        "-PaxLanTest=Host", f"-PaxLanTestOutput={out}", *protocol,
    ]
    host = None
    try:
        send(local_commands, context_file)
        with (out / "Windows-process.log").open("wb") as stream:
            host = subprocess.Popen(windows_args, cwd=windows.parent, stdout=stream,
                                    stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)
            start = time.monotonic()
            ready = out / "Host.ready.json"
            while not ready.is_file():
                if host.poll() is not None or time.monotonic() - start > 120:
                    raise RuntimeError("The Win64 host did not reach listen-server readiness.")
                time.sleep(0.25)
            send(ready, remote + "/" + ready.name)
            launch = shell("am", "start", "-W", "-n", resolve, timeout=90)
            (out / "Android-launch.log").write_text(launch.stdout + launch.stderr, encoding="utf-8")
            uploaded = {ready.name}
            while time.monotonic() - start < 320:
                for name in shell("ls", "-1", remote).stdout.splitlines():
                    if name.startswith("Client.") and PHASE.fullmatch(name) and not (out / name).exists():
                        adb("pull", remote + "/" + name, str(out / name))
                if (out / "Host.final.json").is_file() and (out / "Client.final.json").is_file():
                    break
                if host.poll() not in (None, 0):
                    raise RuntimeError("The Win64 LAN driver exited with a failure.")
                for path in out.glob("Host.*.json"):
                    # The client exits before the host can record a disconnect and finish.
                    # Keep both terminal host receipts local for validation.
                    if (PHASE.fullmatch(path.name) and path.name not in uploaded
                            and path.name not in {"Host.disconnected.json", "Host.final.json"}):
                        send(path, remote + "/" + path.name)
                        uploaded.add(path.name)
                time.sleep(0.35)
            if host.wait(timeout=20) != 0:
                raise RuntimeError("The Win64 LAN driver reported an unsuccessful result.")
        salvage_proof = validate_receipts(out, format_version)
        result = {"pass": True, "profile": PROFILE,
                  "domainFormatVersion": format_version,
                  "researchPacingVersion": 0 if args.legacy_profile else 1,
                  "androidAbi": abi[1], "androidSdk": android_sdk,
                  "androidSoftwareRenderingAllowed": args.android_software_rendering,
                  "windowsRole": "Host", "androidRole": "Client", "avd": avd, "package": package,
                  "windowsExecutableSha256": windows_hash, "androidApkSha256": apk_hash}
        if format_version >= SALVAGE_FORMAT:
            result.update(releaseVersion=release_version, salvageVersion=1, salvage=salvage_proof)
        if args.fleet_routes:
            result.update(fleetRoutingVersion=1, fleetRoute=validate_route_receipts(out))
        if free_travel:
            result.update(freeTravelVersion=1, fleetRoutingVersion=0, freeTravel=validate_free_travel_receipts(out, format_version))
        if range_tactics:
            result.update(rangeTacticsVersion=1, rangeTactics=validate_range_tactics_receipts(out, format_version))
        if escort:
            result.update(escortVersion=1, escort=validate_escort_receipts(out, format_version))
        if args.current_campaign:
            if (sha256(windows), sha256(android)) != (windows_hash, apk_hash):
                raise RuntimeError("A tested release binary changed during the crossplay run.")
            final = read_receipt(out, "Host.final")
            result.update({field: final[field] for field in CURRENT_CAMPAIGN_FIELDS})
            result["installedAndroidApkSha256"] = installed_apk_hash
        (out / "crossplay.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    finally:
        if host is not None and host.poll() is None:
            host.terminate()
            host.wait(timeout=20)
        try:
            logs = adb("logcat", "-d", "-t", "1900", check=False, timeout=15)
            (out / "Android-process.log").write_text(logs.stdout, encoding="utf-8")
        finally:
            try:
                shell("am", "force-stop", package, check=False, timeout=15)
            finally:
                shell("rm", "-f", context_file, check=False, timeout=15)


if __name__ == "__main__":
    run_with_adb_cleanup(main)
