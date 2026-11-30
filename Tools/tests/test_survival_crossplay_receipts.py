"""Acceptance receipt regressions for real Sector Survival co-op."""

import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
from test_survival_crossplay import validate_receipts


class SurvivalCrossplayProofTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        for role, mode, entry, player_id in (("Host", 2, "ready", 1), ("Client", 3, "connected", 2)):
            for index, phase in enumerate((entry, "wave", "shop", "purchase", "next_wave", "final")):
                sample = {
                    "role": role, "netMode": mode, "realNetDriver": True, "serverConnection": role == "Client",
                    "clientConnections": int(role == "Host" and phase != entry), "releaseVersion": "0.6.9",
                    "pass": True, "phase": phase, "playerId": player_id,
                    "simulationRulesVersion": 2, "peakSpawnTelegraphs": (0, 4, 6, 6, 6, 6)[index],
                    "wave": (0, 1, 1, 1, 2, 2)[index], "phaseKind": (0, 1, 2, 2, 1, 1)[index],
                    "serverTick": str((0, 20 + player_id, 600, 600, 599 + player_id, 633 + player_id)[index]),
                    "elapsedSeconds": (0, 1, 31, 32, 33, 34)[index] + (player_id - 1) * .1,
                    "waveStartEvent": "13" if index >= 1 else "0",
                    "shopEvent": "143" if index >= 2 else "0",
                    "nextWaveEvent": "152" if index >= 4 else "0",
                    "enemiesObserved": index >= 2, "projectilesObserved": index >= 2,
                    "ownInputAcknowledged": index >= 2, "inputSequence": 83 if index >= 2 else 0,
                    "currency": 24 if index < 3 else 16,
                    "inBytes": 400, "outBytes": 300, "inTotalBytes": 12000, "outTotalBytes": 9000,
                    "observedNetworkSeconds": 33.3, "averageInBytesPerSecond": 401.1,
                    "averageOutBytesPerSecond": 295.0, "peakReportedInBytesPerSecond": 600,
                    "peakReportedOutBytesPerSecond": 420,
                }
                if phase == "purchase":
                    sample.update(purchaseOfferId=50 + player_id, purchaseKind=1, purchaseDefinitionId=7,
                                  purchasePrice=8, purchaseCurrencyBefore=24,
                                  purchaseQuantityBefore=0, purchaseQuantityAfter=1)
                (self.root / f"{role}.{phase}.json").write_text(json.dumps(sample), encoding="utf-8")

    def replace(self, filename, **updates):
        path = self.root / (filename + ".json")
        sample = json.loads(path.read_text(encoding="utf-8"))
        sample.update(updates)
        path.write_text(json.dumps(sample), encoding="utf-8")

    def test_shared_events_allow_asynchronous_replication_ticks_and_same_item(self):
        proof = validate_receipts(self.root, "0.6.9")
        self.assertNotEqual(proof["Host"]["serverTicks"], proof["Client"]["serverTicks"])
        self.assertEqual(proof["Host"]["events"], {
            "waveStartEvent": 13, "shopEvent": 143, "nextWaveEvent": 152,
        })
        self.assertEqual(proof["Host"]["purchase"]["definitionId"], proof["Client"]["purchase"]["definitionId"])
        self.assertNotEqual(proof["Host"]["purchase"]["offerId"], proof["Client"]["purchase"]["offerId"])

    def use_current_release(self, rules=4):
        for path in self.root.glob('*.json'):
            self.replace(path.stem, releaseVersion='0.7.4', simulationRulesVersion=rules)

    def test_074_requires_the_exact_current_fourth_rules_revision(self):
        self.use_current_release()
        proof = validate_receipts(self.root, '0.7.4')
        self.assertEqual(proof['Host']['simulationRulesVersion'], 4)
        self.assertEqual(proof['Client']['simulationRulesVersion'], 4)
        for wrong in (2, 3, 5):
            with self.subTest(wrong=wrong):
                self.replace('Client.next_wave', simulationRulesVersion=wrong)
                with self.assertRaisesRegex(ValueError, 'simulation rules'):
                    validate_receipts(self.root, '0.7.4')

    def test_073_still_requires_historical_second_rules_revision(self):
        for path in self.root.glob('*.json'):
            self.replace(path.stem, releaseVersion='0.7.3')
        self.assertEqual(validate_receipts(self.root, '0.7.3')['Host']['simulationRulesVersion'], 2)
        self.replace('Client.next_wave', simulationRulesVersion=4)
        with self.assertRaisesRegex(ValueError, 'simulation rules'):
            validate_receipts(self.root, '0.7.3')

    def test_client_cannot_substitute_a_standalone_or_listen_receipt(self):
        self.replace("Client.connected", netMode=2, serverConnection=False)
        with self.assertRaisesRegex(ValueError, "NetDriver"):
            validate_receipts(self.root, "0.6.9")

    def test_client_must_replicate_the_current_simulation_rules(self):
        proof = validate_receipts(self.root, "0.6.9")
        self.assertEqual(proof["Host"]["simulationRulesVersion"], 2)
        self.assertEqual(proof["Client"]["simulationRulesVersion"], 2)
        self.replace("Client.next_wave", simulationRulesVersion=1)
        with self.assertRaisesRegex(ValueError, "simulation rules"):
            validate_receipts(self.root, "0.6.9")

    def test_both_peers_must_see_bounded_spawn_warnings_before_the_shop(self):
        self.assertEqual(validate_receipts(self.root, "0.6.9")["Client"]["peakSpawnTelegraphs"], 6)
        for phase in ("wave", "shop"):
            self.replace(f"Client.{phase}", peakSpawnTelegraphs=0)
        with self.assertRaisesRegex(ValueError, "spawn warnings"):
            validate_receipts(self.root, "0.6.9")
        self.replace("Client.shop", peakSpawnTelegraphs=49)
        with self.assertRaisesRegex(ValueError, "spawn warning cap"):
            validate_receipts(self.root, "0.6.9")

    def test_stale_event_or_ordered_but_mismatched_event_is_rejected(self):
        self.replace("Client.next_wave", nextWaveEvent="140")
        with self.assertRaisesRegex(ValueError, "stale or unordered"):
            validate_receipts(self.root, "0.6.9")
        self.replace("Client.next_wave", nextWaveEvent="153")
        self.replace("Client.final", nextWaveEvent="153")
        with self.assertRaisesRegex(ValueError, "authoritative event sequences differ"):
            validate_receipts(self.root, "0.6.9")

    def test_shortcut_to_first_shop_does_not_count_as_a_full_wave(self):
        self.replace("Host.shop", serverTick="470")
        self.replace("Host.purchase", serverTick="470")
        with self.assertRaisesRegex(ValueError, "full first wave"):
            validate_receipts(self.root, "0.6.9")

    def test_same_remote_purchase_or_incorrect_charge_is_rejected(self):
        self.replace("Client.purchase", currency=18)
        with self.assertRaisesRegex(ValueError, "positive-cost purchase"):
            validate_receipts(self.root, "0.6.9")
        self.replace("Client.purchase", currency=16, purchaseOfferId=51)
        with self.assertRaisesRegex(ValueError, "separate player and purchase offer"):
            validate_receipts(self.root, "0.6.9")

    def test_receipt_must_prove_owned_input_and_real_traffic(self):
        self.replace("Host.shop", ownInputAcknowledged=False)
        with self.assertRaisesRegex(ValueError, "owned input ACK"):
            validate_receipts(self.root, "0.6.9")
        self.replace("Host.shop", ownInputAcknowledged=True)
        self.replace("Client.final", averageInBytesPerSecond=0)
        with self.assertRaisesRegex(ValueError, "network rate"):
            validate_receipts(self.root, "0.6.9")

    def test_duplicate_native_receipt_field_or_wrong_release_is_rejected(self):
        path = self.root / "Host.ready.json"
        original = path.read_text(encoding="utf-8")
        path.write_text(original[:-1] + ', "netMode": 2}', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Duplicate field"):
            validate_receipts(self.root, "0.6.9")
        path.write_text(original, encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Wrong release"):
            validate_receipts(self.root, "0.6.8")


if __name__ == "__main__":
    unittest.main()
