import hashlib
import json
from pathlib import Path
from subprocess import CompletedProcess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import publish_paired_release as publisher
from test_crossplay import (
    CURRENT_CAMPAIGN_FORMAT, ESCORT_PHASES, FREE_TRAVEL_PHASES, RANGE_TACTICS_FORMAT, SALVAGE_PHASES,
    validate_escort_receipts, validate_free_travel_receipts, validate_movement_profile,
    validate_range_tactics_receipts, validate_receipts, verify_installed_apk,
)


class RangeTacticsEvidenceTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)

    def write(self, name, record):
        path = self.directory / (name + ".json")
        path.write_text(json.dumps(record), encoding="utf-8")
        return path

    def write_range_receipts(self, **client_overrides):
        profile = dict(combatFeedbackVersion=1, domainFormatVersion=10, domainRulesVersion=2,
                       researchPacingVersion=1, salvageVersion=1, freeTravelVersion=1,
                       fleetRoutingVersion=0, rangeTacticsVersion=1, paused=True,
                       tick="42", hash="12345", campaignGeneration="2")
        profile["pass"] = True
        self.write("Host.salvage_ready", dict(profile, role="Host", phase="salvage_ready", empire=0))
        client = dict(profile, role="Client", phase="keep_range_rejected", empire=1,
                      detail="Dieses Schiff ist in keinem laufenden Gefecht.")
        client.update(client_overrides)
        self.write("Client.keep_range_rejected", client)

    def test_historical_movement_profile_does_not_require_new_field(self):
        legacy = dict(freeTravelVersion=1, fleetRoutingVersion=0)
        validate_movement_profile(legacy, 9, "Host.final")
        with self.assertRaisesRegex(ValueError, "wrong range tactics profile"):
            validate_movement_profile(legacy, 10, "Host.final")
        with self.assertRaisesRegex(ValueError, "wrong range tactics profile"):
            validate_movement_profile(dict(legacy, rangeTacticsVersion=1), 9, "Host.final")

    def test_rpc_receipt_requires_the_specific_response_and_frozen_snapshot(self):
        self.write_range_receipts()
        self.assertEqual(validate_range_tactics_receipts(self.directory),
                         dict(tick="42", hash="12345", campaignGeneration="2", outsideBattleRejected=True))
        for altered, message in (
                ({"campaignGeneration": "3"}, "preserve the paused host state"),
                ({"hash": "12346"}, "preserve the paused host state"),
                ({"detail": "Ungültiger Netzwerkbefehl."}, "live-battle restriction"),
                ({"rangeTacticsVersion": 0}, "wrong range tactics profile"),
        ):
            with self.subTest(altered=altered), self.assertRaisesRegex(ValueError, message):
                self.write_range_receipts(**altered)
                validate_range_tactics_receipts(self.directory)

    def test_current_campaign_requires_all_three_current_setup_flags(self):
        profile = dict(domainFormatVersion=14, freeTravelVersion=1, fleetRoutingVersion=0, rangeTacticsVersion=1, escortVersion=1,
                       combatBalanceVersion=1, frontierSectorVersion=1, freePortVersion=1)
        validate_movement_profile(profile, 14, "Host.final")
        for field in ("combatBalanceVersion", "frontierSectorVersion", "freePortVersion"):
            legacy = {name: value for name, value in profile.items() if name != field}
            validate_movement_profile(legacy, 11, "Client.final")
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, field):
                validate_movement_profile(legacy, 14, "Client.final")
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, field):
                validate_movement_profile(dict(profile, **{field: True}), 14, "Client.final")

    def current_profile(self):
        return {"pass": True, "paused": True, "domainFormatVersion": CURRENT_CAMPAIGN_FORMAT,
                "combatFeedbackVersion": 1, "domainRulesVersion": 2, "researchPacingVersion": 1,
                "salvageVersion": 1, "freeTravelVersion": 1, "fleetRoutingVersion": 0, "rangeTacticsVersion": 1,
                "escortVersion": 1, "combatBalanceVersion": 1, "frontierSectorVersion": 1, "freePortVersion": 1}

    def write_escort_receipts(self, profile):
        profile = dict(profile, escortShipId=21, escortProtectedShipId=22, escortBattleId=23,
                       protectedMoveTarget=[0, 0], tick="42")
        states = (
            ("4", "2", 0, 0, False, [0, 0]),
            ("5", "2", 22, 25, False, [0, 0]),
            ("5", "3", 22, 25, False, [0, 0]),
            ("6", "3", 0, 0, True, [1750, -325]),
        )
        for phase, (digest, generation, target, cover, moving, destination) in zip(ESCORT_PHASES, states):
            for role in ("Host", "Client"):
                receipt = dict(profile, role=role, phase=phase, empire=int(role == "Client"), hash=digest,
                               campaignGeneration=generation, escortCurrentTarget=target, escortProtectionPercent=cover,
                               escortManualMove=moving, escortMoveTarget=destination)
                self.write(f"{role}.{phase}", receipt)
        self.write("Client.escort_cease_rejected", dict(receipt, phase="escort_cease_rejected",
                                                       detail="Das Schiff führt keinen Angriff aus."))
        return receipt

    def test_current_campaign_escort_preserves_legacy_validation(self):
        receipt = self.write_escort_receipts(self.current_profile())
        with self.assertRaisesRegex(ValueError, "Unexpected receipt identity or profile"):
            validate_escort_receipts(self.directory)
        self.assertEqual(validate_escort_receipts(self.directory, 14)["protectionPercent"], 25)
        self.write("Client.escort_overridden", dict(receipt, domainFormatVersion=11))
        with self.assertRaisesRegex(ValueError, "Unexpected receipt identity or profile"):
            validate_escort_receipts(self.directory, 14)

    def test_current_campaign_checks_installed_apk_bytes(self):
        expected = hashlib.sha256(b"Release artifact").hexdigest()
        installed = "/data/app/signed/base.apk"

        def report_install(digest):
            def shell(*command, **options):
                if command == ("pm", "path", "com.chaotikkk.paxaeterna"):
                    return CompletedProcess(command, 0, stdout=f"package:{installed}\n")
                self.assertEqual(command, ("sha256sum", installed))
                return CompletedProcess(command, 0, stdout=f"{digest}  {installed}\n")
            return shell

        self.assertEqual(verify_installed_apk(report_install(expected), "com.chaotikkk.paxaeterna", expected), expected)
        with self.assertRaisesRegex(RuntimeError, "does not match the tested release file"):
            verify_installed_apk(report_install("0" * 64), "com.chaotikkk.paxaeterna", expected)

    def write_current_campaign_receipts(self, profile):
        def write_phase(name, **fields):
            role, phase = name.split(".")
            self.write(name, dict(profile, role=role, phase=phase, empire=int(role == "Client"), **fields))

        for name in ("Host.final", "Client.final", "Host.connected", "Client.connected",
                     "Host.pause_verified", "Client.pause_synced"):
            write_phase(name, tick="1", hash="2")
        for name in SALVAGE_PHASES:
            write_phase(name, tick="40", hash="3", replaced="2" if name.endswith("_restored") else "1",
                        detail="Dieses Schiff wurde bereits geborgen.")
        for name in FREE_TRAVEL_PHASES:
            arrived = name.endswith("_arrived")
            write_phase(name, tick="40" if arrived else "32", hash="3" if arrived else "2",
                        campaignGeneration="2" if name.endswith("_departed") else "3",
                        freeTravelShipIds=[21, 22], freeTravelDestinationSystemId=3, freeTravelFuel=[0, 0],
                        freeTravelTransitTicks=[0, 0] if arrived else [3, 4])
        write_phase("Host.salvage_ready", tick="40", hash="3", campaignGeneration="3")
        write_phase("Client.keep_range_rejected", tick="40", hash="3", campaignGeneration="3",
                    detail="Dieses Schiff ist in keinem laufenden Gefecht.")
        self.write_escort_receipts(profile)

    def test_fog_campaign_validates_every_existing_rule_flag(self):
        profile = dict(self.current_profile(), domainFormatVersion=16)
        validate_movement_profile(profile, 16, "Host.final")
        for field in ("freeTravelVersion", "rangeTacticsVersion", "escortVersion",
                      "combatBalanceVersion", "frontierSectorVersion", "freePortVersion"):
            invalid = dict(profile)
            invalid.pop(field)
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_movement_profile(invalid, 16, "Host.final")
        with self.assertRaises(ValueError):
            validate_movement_profile(dict(profile, domainFormatVersion=14), 16, "Host.final")

    def test_fog_campaign_retains_all_positive_escort_phase_checks(self):
        profile = dict(self.current_profile(), domainFormatVersion=16)
        self.write_escort_receipts(profile)
        try:
            summary = validate_escort_receipts(self.directory, 16)
        except ValueError as error:
            self.fail(f"The current fog campaign must support the complete escort proof: {error}")
        self.assertTrue(summary["assigned"])
        receipt = json.loads((self.directory / "Client.escort_overridden.json").read_text())
        self.write("Client.escort_overridden", dict(receipt, domainFormatVersion=14))
        with self.assertRaises(ValueError):
            validate_escort_receipts(self.directory, 16)

    def test_074_publisher_requires_the_actual_fog_campaign_and_exact_pair(self):
        binary = b"Shipping fog campaign artifact"
        windows = self.directory / "paired.zip"
        with zipfile.ZipFile(windows, "w") as archive:
            archive.writestr(publisher.WINDOWS_BINARY, binary)
        apk_hash = hashlib.sha256(b"Signed fog campaign APK").hexdigest()
        profile = self.current_profile()
        self.write_current_campaign_receipts(profile)
        for path in self.directory.glob("*.json"):
            receipt = json.loads(path.read_text())
            receipt["domainFormatVersion"] = 16
            path.write_text(json.dumps(receipt))
        summaries = dict(salvage=validate_receipts(self.directory, 16),
                         freeTravel=validate_free_travel_receipts(self.directory, 16),
                         rangeTactics=validate_range_tactics_receipts(self.directory, 16),
                         escort=validate_escort_receipts(self.directory, 16))
        live = dict(profile, domainFormatVersion=16, profile=publisher.PROFILE, releaseVersion="0.7.4",
                    windowsRole="Host", androidRole="Client", androidApkSha256=apk_hash,
                    installedAndroidApkSha256=apk_hash,
                    windowsExecutableSha256=hashlib.sha256(binary).hexdigest(), **summaries)
        proof = self.write("fog-crossplay", live)
        try:
            publisher.check_current_campaign_proof("0.7.4", proof, windows, apk_hash)
            publisher.check_crossplay_proof("0.7.4", proof, windows, apk_hash)
        except ValueError as error:
            self.fail(f"Release 0.7.4 must validate its current format-16 evidence: {error}")
        for altered in (dict(domainFormatVersion=14), dict(installedAndroidApkSha256="0" * 64),
                        dict(escort={}), dict(freePortVersion=True)):
            with self.subTest(altered=altered), self.assertRaises(ValueError):
                self.write("fog-crossplay", dict(live, **altered))
                publisher.check_current_campaign_proof("0.7.4", proof, windows, apk_hash)

    def test_069_publisher_requires_current_campaign_in_addition_to_legacy_proof(self):
        publisher.check_current_campaign_proof("0.6.8", None, None, None)
        with self.assertRaisesRegex(ValueError, "require.*campaign format 14"):
            publisher.check_current_campaign_proof("0.6.9", None, None, None)
        old = self.write("legacy-crossplay", dict(self.current_profile(), domainFormatVersion=11,
                                                  profile=publisher.PROFILE, windowsRole="Host", androidRole="Client",
                                                  androidApkSha256="a" * 64))
        with self.assertRaisesRegex(ValueError, "campaign format 14"):
            publisher.check_current_campaign_proof("0.6.9", old, None, "a" * 64)

    def test_069_publisher_recomputes_current_campaign_and_binds_the_exact_pair(self):
        binary = b"Current Windows Shipping test artifact"
        windows = self.directory / "paired.zip"
        with zipfile.ZipFile(windows, "w") as archive:
            archive.writestr(publisher.WINDOWS_BINARY, binary)
        apk_hash = hashlib.sha256(b"Actual Android test artifact").hexdigest()
        profile = self.current_profile()
        live = dict(profile, profile=publisher.PROFILE, releaseVersion="0.6.9", windowsRole="Host", androidRole="Client",
                    androidApkSha256=apk_hash, installedAndroidApkSha256=apk_hash,
                    windowsExecutableSha256=hashlib.sha256(binary).hexdigest(),
                    salvage={}, freeTravel={}, rangeTactics={}, escort={})
        proof = self.write("current-crossplay", live)
        with self.assertRaises(FileNotFoundError):
            publisher.check_current_campaign_proof("0.6.9", proof, windows, apk_hash)

        self.write_current_campaign_receipts(profile)
        live.update(salvage=validate_receipts(self.directory, CURRENT_CAMPAIGN_FORMAT),
                    freeTravel=validate_free_travel_receipts(self.directory, CURRENT_CAMPAIGN_FORMAT),
                    rangeTactics=validate_range_tactics_receipts(self.directory, CURRENT_CAMPAIGN_FORMAT),
                    escort=validate_escort_receipts(self.directory, CURRENT_CAMPAIGN_FORMAT))
        self.write("current-crossplay", live)
        publisher.check_current_campaign_proof("0.6.9", proof, windows, apk_hash)
        for field, invalid_value, message in (
                ("androidApkSha256", "0" * 64, "campaign format 14"),
                ("installedAndroidApkSha256", "0" * 64, "installed APK"),
                ("windowsExecutableSha256", "0" * 64, "Shipping executable"),
                ("freePortVersion", True, "freePortVersion"),
                ("escort", {}, "escort summary"),
        ):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, message):
                self.write("current-crossplay", dict(live, **{field: invalid_value}))
                publisher.check_current_campaign_proof("0.6.9", proof, windows, apk_hash)

        self.write("current-crossplay", live)
        client = json.loads((self.directory / "Client.connected.json").read_text(encoding="utf-8"))
        self.write("Client.connected", dict(client, frontierSectorVersion=0))
        with self.assertRaisesRegex(ValueError, "frontierSectorVersion.*Client.connected"):
            publisher.check_current_campaign_proof("0.6.9", proof, windows, apk_hash)

    def test_065_publisher_requires_format_10_and_the_original_rpc_receipts(self):
        binary = b"A placeholder for the test Windows executable."
        windows_zip = self.directory / "paired.zip"
        with zipfile.ZipFile(windows_zip, "w") as archive:
            archive.writestr(publisher.WINDOWS_BINARY, binary)
        live = dict(profile=publisher.PROFILE, domainFormatVersion=9,
                    researchPacingVersion=1, windowsRole="Host", androidRole="Client",
                    androidApkSha256="same-apk", windowsExecutableSha256=hashlib.sha256(binary).hexdigest(),
                    releaseVersion="0.6.4", salvageVersion=1, freeTravelVersion=1, fleetRoutingVersion=0,
                    salvage={"payout": "Materials"}, freeTravel={"arrived": True})
        live["pass"] = True
        proof = self.write("crossplay", live)
        with patch.object(publisher, "validate_receipts", return_value=live["salvage"]), \
                patch.object(publisher, "validate_free_travel_receipts", return_value=live["freeTravel"]):
            publisher.check_crossplay_proof("0.6.4", proof, windows_zip, "same-apk")
            with self.assertRaisesRegex(ValueError, "campaign format 10"):
                publisher.check_crossplay_proof("0.6.5", proof, windows_zip, "same-apk")
            self.write_range_receipts()
            live.update(domainFormatVersion=RANGE_TACTICS_FORMAT, releaseVersion="0.6.5", rangeTacticsVersion=1,
                        rangeTactics=validate_range_tactics_receipts(self.directory))
            self.write("crossplay", live)
            publisher.check_crossplay_proof("0.6.5", proof, windows_zip, "same-apk")
            self.write_range_receipts(detail="Ungültiger Netzwerkbefehl.")
            with self.assertRaisesRegex(ValueError, "live-battle restriction"):
                publisher.check_crossplay_proof("0.6.5", proof, windows_zip, "same-apk")


    def test_068_publisher_requires_live_escort_receipts_and_format_11(self):
        binary = b"Shipping executable used by this isolated publisher test"
        archive_path = self.directory / "paired.zip"
        with zipfile.ZipFile(archive_path, "w") as archive:
            archive.writestr(publisher.WINDOWS_BINARY, binary)
        live = dict(profile=publisher.PROFILE, domainFormatVersion=10,
                    researchPacingVersion=1, windowsRole="Host", androidRole="Client",
                    androidApkSha256="paired-apk", windowsExecutableSha256=hashlib.sha256(binary).hexdigest(),
                    releaseVersion="0.6.8", salvageVersion=1, freeTravelVersion=1, fleetRoutingVersion=0,
                    rangeTacticsVersion=1, escortVersion=1,
                    salvage={"payout": "Materials"}, freeTravel={"arrived": True},
                    rangeTactics={"outsideBattleRejected": True}, escort={"assigned": True})
        live["pass"] = True
        proof = self.write("crossplay", live)
        with patch.object(publisher, "validate_receipts", return_value=live["salvage"]), \
                patch.object(publisher, "validate_free_travel_receipts", return_value=live["freeTravel"]), \
                patch.object(publisher, "validate_range_tactics_receipts", return_value=live["rangeTactics"]), \
                patch.object(publisher, "validate_escort_receipts", return_value=live["escort"]):
            with self.assertRaisesRegex(ValueError, "campaign format 11"):
                publisher.check_crossplay_proof("0.6.8", proof, archive_path, "paired-apk")
            live["domainFormatVersion"] = 11
            self.write("crossplay", live)
            publisher.check_crossplay_proof("0.6.8", proof, archive_path, "paired-apk")
            live["escort"] = {"assigned": False}
            self.write("crossplay", live)
            with self.assertRaisesRegex(ValueError, "escort summary"):
                publisher.check_crossplay_proof("0.6.8", proof, archive_path, "paired-apk")


if __name__ == "__main__":
    unittest.main()
