"""Keep old release rosters exact while admitting the six Smart Topology shards."""
from copy import deepcopy
from pathlib import Path
import hashlib
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).parents[1]/'ci'))
import stage_public_project as stage
import verify_public_cook as cook


class DebrisProfileTests(unittest.TestCase):
    def test_pinned_importer_requires_the_exact_historical_bytes(self):
        with TemporaryDirectory() as folder:
            root=Path(folder)
            current=root/'Tools/unreal/Import/import_meshy_system_asset.py'
            current.parent.mkdir(parents=True)
            current.write_bytes(b'current importer with additional roles')
            original=b'original importer snapshot'
            expected=hashlib.sha256(original).hexdigest()
            relative='Assets/Generated/Meshy/importer-snapshots/pinned.py'
            snapshot=root/relative
            snapshot.parent.mkdir(parents=True)
            snapshot.write_bytes(original)
            with patch.dict(stage.PINNED_MESHY_IMPORTERS,{expected:relative},clear=True):
                self.assertEqual(stage.verified_meshy_importer_sha(root,expected),expected)
                snapshot.write_bytes(original+b' altered')
                with self.assertRaisesRegex(ValueError,'snapshot|Snapshot'):
                    stage.verified_meshy_importer_sha(root,expected)
                snapshot.unlink()
                with self.assertRaises((ValueError,FileNotFoundError)):
                    stage.verified_meshy_importer_sha(root,expected)
                with self.assertRaisesRegex(ValueError,'importer|snapshot'):
                    stage.verified_meshy_importer_sha(root,'0'*64)

    def base(self):
        return set(stage.MESHY_RUNTIME_FILES)|set(stage.MESHY_SOURCE_FILES)

    def current(self):
        return self.base()|set(stage.DEBRIS_RUNTIME_FILES)|set(stage.DEBRIS_SOURCE_FILES)

    def test_historical_base_keeps_eight_models_and_forty_packages(self):
        self.assertEqual(len(stage.MESHY_GROUPS),8)
        self.assertEqual(len(stage.MESHY_RUNTIME_FILES),40)
        self.assertEqual(len(stage.required_meshy_files(self.base())),40)

    def test_debris_is_explicit_and_adds_exactly_thirty_packages(self):
        self.assertEqual(len(stage.DEBRIS_GROUPS),6)
        self.assertEqual(len(set(stage.DEBRIS_RUNTIME_FILES)),30)
        actual=stage.required_meshy_files(self.current(),debris_profile=stage.DEBRIS_PROFILE)
        self.assertEqual(set(actual),set(stage.MESHY_RUNTIME_FILES)|set(stage.DEBRIS_RUNTIME_FILES))
        for value in (None,'unknown-debris-profile'):
            with self.subTest(profile=value),self.assertRaisesRegex(ValueError,'debris|Debris'):
                stage.required_meshy_files(self.current(),debris_profile=value)

    def test_missing_extra_or_wrong_case_debris_cannot_be_silently_dropped(self):
        members=self.current()
        for invalid in (members-{stage.DEBRIS_RUNTIME_FILES[0]}, members-{stage.DEBRIS_SOURCE_FILES[0]},
                        members|{'Content/Pax/Generated/Meshy/VisualOverhaul_20261128/Meshes/SM_Unapproved.uasset'},
                        members|{'Assets/Generated/Meshy/20261128-faction-debris/source/private.glb'},
                        (members-{stage.DEBRIS_RUNTIME_FILES[0]})|{stage.DEBRIS_RUNTIME_FILES[0].upper()}):
            with self.subTest(changed=sorted(invalid^members)),self.assertRaises(ValueError):
                stage.required_meshy_files(invalid,debris_profile=stage.DEBRIS_PROFILE)

    def sealed_inputs(self):
        inputs={'files':{name:{'bytes':1,'sha256':'a'*64} for name in self.current()},
                'meshyDebrisProfile':stage.DEBRIS_PROFILE,
                'requiredMeshyFiles':[*stage.MESHY_RUNTIME_FILES,*stage.DEBRIS_RUNTIME_FILES],
                'meshyOriginalSourceProof':{group[0]:{} for group in stage.MESHY_GROUPS}}
        for role,_,_,prepared in stage.DEBRIS_GROUPS:
            path=prepared+'/unreal-import-receipt.json'
            inputs['meshyOriginalSourceProof'][role]={
                'inputKind':'original-text-to-3d','assetUse':'faction-combat-debris',
                'geometryTaskId':'01a223a9-f784-7625-8836-e77cd7fbf9a7',
                'textureTaskId':'01a223b4-f22d-7773-bf2a-93067c9358e4',
                'nativeImportReceipt':path,'nativeImportSha256':inputs['files'][path]['sha256'],
                **{key:'b'*64 for key in ('geometryPromptSha256','texturePromptSha256',
                   'sourceGlbSha256','preparationSha256')}}
        return inputs

    def test_cook_verifier_requires_the_same_full_inventory_and_source_binding(self):
        inputs=self.sealed_inputs()
        expected={cook.project_package(name) for name in inputs['requiredMeshyFiles']}
        self.assertEqual(cook.required_meshy_assets(inputs),expected)
        broken=deepcopy(inputs)
        role=stage.DEBRIS_GROUPS[0][0]
        broken['meshyOriginalSourceProof'][role]['nativeImportSha256']='c'*64
        with self.assertRaisesRegex(ValueError,'debris|Debris'):
            cook.required_meshy_assets(broken)
        broken=deepcopy(inputs)
        broken['meshyOriginalSourceProof'].pop(role)
        with self.assertRaisesRegex(ValueError,'debris|Debris'):
            cook.required_meshy_assets(broken)


if __name__=='__main__': unittest.main()
