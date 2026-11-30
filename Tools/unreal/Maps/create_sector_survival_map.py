"""Create the independent, non-partitioned arena world after compiling PaxGame."""
import hashlib
import json
from pathlib import Path
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
destination = '/Game/Pax/Maps/SectorSurvival'
mode = unreal.load_class(None, '/Script/PaxGame.PaxSectorSurvivalGameMode')
if mode is None:
    raise RuntimeError('Compile the Sector Survival GameMode before creating its world')
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(destination):
    if not levels.load_level(destination):
        raise RuntimeError('Cannot load existing arena world for validation')
else:
    if not levels.new_level(destination):
        raise RuntimeError('Could not create independent arena world')
world = levels.get_current_level().get_outer()
settings = world.get_world_settings()
previous = settings.get_editor_property('default_game_mode')
if previous is not None and previous != mode:
    raise RuntimeError('Existing arena belongs to another GameMode')
settings.set_editor_property('default_game_mode', mode)
settings.set_editor_property('enable_world_bounds_checks', False)
if not levels.save_current_level():
    raise RuntimeError('Could not save the arena world')
package = root / 'Content/Pax/Maps/SectorSurvival.umap'
if not package.is_file() or not package.stat().st_size:
    raise RuntimeError('The saved arena package is missing')
receipt = {
    'map': destination,
    'gameMode': mode.get_path_name(),
    'bytes': package.stat().st_size,
    'sha256': hashlib.sha256(package.read_bytes()).hexdigest(),
    'presentation': 'GameMode creates its owned visual stage, lights and pooled actors at BeginPlay',
}
target = root / 'Saved/Survival/ArenaMapReceipt.json'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
unreal.log('PAX_SURVIVAL_MAP ' + json.dumps(receipt))
