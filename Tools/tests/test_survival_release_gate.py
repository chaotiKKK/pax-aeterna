"""A new release cannot omit the arena's exact-binary Android co-op proof."""
import hashlib
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).parents[1] / 'ci'))
import publish_paired_release as publisher


class SurvivalReleaseGateTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.binary = b'Shipping executable used by the test'
        self.windows = self.root / 'pair.zip'
        with zipfile.ZipFile(self.windows, 'w') as package:
            package.writestr(publisher.WINDOWS_BINARY, self.binary)
        self.proof = self.root / 'survival-crossplay.json'
        self.roles = {'Host': {'events': {'waveStartEvent': 1, 'shopEvent': 22, 'nextWaveEvent': 25}}, 'Client': {'events': {'waveStartEvent': 1, 'shopEvent': 22, 'nextWaveEvent': 25}}}
        self.record = dict(schema=1, profile='pax-sector-survival-crossplay', pair='Windows-Android',
                           releaseVersion='0.6.9', package='com.chaotikkk.paxaeterna',
                           androidApkSha256='a' * 64, windowsExecutableSha256=hashlib.sha256(self.binary).hexdigest(),
                           androidProtectedFilesUnchanged=True, androidAppIdBefore='10229', androidAppIdAfter='10229',
                           androidUidBefore='2000', androidUidAfter='2000', roles=self.roles)
        self.record['pass'] = True

    def check(self):
        self.proof.write_text(json.dumps(self.record), encoding='utf-8')
        with patch.object(publisher, 'validate_survival_receipts', return_value=self.roles):
            publisher.check_survival_proof('0.6.9', self.proof, self.windows, 'a' * 64)

    def test_exact_pair_with_original_receipts_is_accepted(self):
        self.check()

    def test_old_release_does_not_gain_a_new_requirement(self):
        publisher.check_survival_proof('0.6.8', None, None, None)
        with self.assertRaisesRegex(ValueError, 'require packaged'):
            publisher.check_survival_proof('0.6.9', None, None, None)

    def test_wrong_apk_windows_client_only_or_changed_saved_data_rejected(self):
        for key, value in [('pair', 'Windows-Windows'), ('androidApkSha256', 'b' * 64),
                           ('androidProtectedFilesUnchanged', False), ('androidAppIdAfter', '10230'),
                           ('androidUidAfter', '0'), ('windowsExecutableSha256', 'b' * 64)]:
            with self.subTest(key=key):
                old = self.record[key]
                self.record[key] = value
                with self.assertRaises(ValueError):
                    self.check()
                self.record[key] = old

    def test_modified_summary_cannot_replace_original_receipts(self):
        self.record['roles'] = {'Host': {}, 'Client': {}}
        with self.assertRaisesRegex(ValueError, 'original network'):
            self.check()

    def test_asset_profile_keeps_prior_release_contracts(self):
        self.assertEqual(publisher.asset_profile('0.6.7'), publisher.META_PROFILE)
        self.assertEqual(publisher.asset_profile('0.6.8'), publisher.NASA_TITLE_PROFILE)
        self.assertEqual(publisher.asset_profile('0.6.9'), publisher.SURVIVAL_PROFILE)


if __name__ == '__main__':
    unittest.main()
