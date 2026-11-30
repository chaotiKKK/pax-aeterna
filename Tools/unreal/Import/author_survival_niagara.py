"""Author only the additive Sector Survival Niagara variants; no mesh or audio import."""
from __future__ import annotations

import importlib.util
import json
from pathlib import Path

import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
SCRIPT = PROJECT / 'Tools/unreal/Import/pax_survival_niagara.py'
CATALOG = PROJECT / 'Assets/Survival/catalog.json'

spec = importlib.util.spec_from_file_location('pax_survival_niagara', SCRIPT)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

catalog = json.loads(CATALOG.read_text(encoding='utf-8-sig'))
module.preflight()
rows = module.build('/Game/Pax/Survival', catalog['vfxPolicy'])
print('PaxSurvivalNiagara authored/verified', len(rows), 'systems')
for row in rows:
    print('PaxSurvivalNiagara', row['path'], 'emitters', row['cpuEmitterCount'], 'sprites', row['spawnedSprites'])
