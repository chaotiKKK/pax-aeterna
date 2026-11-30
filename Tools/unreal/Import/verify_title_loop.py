"""Verify the imported main menu loop is loadable, looping and on disk."""
import os

import unreal

PATH = '/Game/Pax/Audio/Studio/S_TitleSpace.S_TitleSpace'
PACKAGE = os.path.join(unreal.Paths.project_dir(), 'Content/Pax/Audio/Studio/S_TitleSpace.uasset')

asset = unreal.EditorAssetLibrary.load_asset(PATH) if unreal.EditorAssetLibrary.does_asset_exist(PATH) else None
ok = isinstance(asset, unreal.SoundWave)
if ok:
    duration = float(asset.get_editor_property('duration'))
    looping = bool(asset.get_editor_property('looping'))
    virtualization = asset.get_editor_property('virtualization_mode')
    on_disk = os.path.isfile(PACKAGE)
    print(f'PAXTITLE path={PATH} class={asset.get_class().get_name()} loop={looping} '
          f'duration={duration:.3f} virtual={virtualization} disk={on_disk} bytes={os.path.getsize(PACKAGE) if on_disk else 0}')
    ok = on_disk and looping and abs(duration - 12.215) < .01
print('PAXTITLE result', 'valid' if ok else 'invalid')
if not ok:
    raise RuntimeError('Main menu loop asset is missing or not configured as a seamless loop')
