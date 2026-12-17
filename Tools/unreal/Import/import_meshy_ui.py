"""Import and check one new, sealed set of five Meshy UI textures in Unreal Editor."""

import hashlib
import json
import os
from pathlib import Path
import uuid

import unreal


DESTINATION = '/Game/Pax/UI/Meshy'
SIZES = {
    'T_MeshyButtonFace': (256, 256),
    'T_MeshyPanelFrame': (256, 256),
    'T_MeshyMenuBackground': (1024, 512),
    'T_MeshyNavGlyphs': (512, 512),
    'T_MeshyCommandGlyphs': (512, 512),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(texture, size):
    if not isinstance(texture, unreal.Texture2D):
        raise ValueError('The imported object is not a Texture2D.')
    if (texture.blueprint_get_size_x(), texture.blueprint_get_size_y()) != size:
        raise ValueError(f'Unexpected dimensions for {texture.get_name()}')
    expected = {
        'srgb': True,
        'compression_settings': unreal.TextureCompressionSettings.TC_EDITOR_ICON,
        'lod_group': unreal.TextureGroup.TEXTUREGROUP_UI,
        'mip_gen_settings': unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
        'never_stream': True,
        'address_x': unreal.TextureAddress.TA_CLAMP,
        'address_y': unreal.TextureAddress.TA_CLAMP,
    }
    for prop, value in expected.items():
        if texture.get_editor_property(prop) != value:
            raise ValueError(f'Unexpected {prop} on {texture.get_name()}')


def run():
    source = Path(os.environ['PAX_MESHY_UI_SOURCE_RECEIPT']).resolve(strict=True)
    evidence = Path(os.environ['PAX_MESHY_UI_IMPORT_RECEIPT'])
    roster = json.loads(source.read_text(encoding='utf-8'))
    records = {row['asset']: row for row in roster['textures']}
    if roster['schema'] != 1 or len(roster['textures']) != len(SIZES) or set(records) != set(SIZES):
        raise ValueError('An unexpected UI texture roster was provided.')
    library = unreal.EditorAssetLibrary
    prepared = {}
    for name, size in SIZES.items():
        record = records[name]
        if record['file'] != name + '.png' or tuple(record['size']) != size:
            raise ValueError(f'Invalid import record for {name}')
        file = source.parent / record['file']
        if sha(file) != record['sha256']:
            raise ValueError(f'PNG checksum mismatch for {name}')
        final = f'{DESTINATION}/{name}'
        if library.does_asset_exist(final):
            raise ValueError(f'Refusing to overwrite {final}')
        prepared[name] = file

    stage = '/Game/PaxImportStaging/MeshyUI_' + uuid.uuid4().hex
    assets = unreal.AssetToolsHelpers.get_asset_tools()
    for name, file in prepared.items():
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', str(file))
        task.set_editor_property('destination_path', stage)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', False)
        task.set_editor_property('save', False)
        assets.import_asset_tasks([task])
        texture = library.load_asset(f'{stage}/{name}')
        if not isinstance(texture, unreal.Texture2D):
            raise ValueError(f'Texture import failed for {name}')
        texture.set_editor_property('srgb', True)
        texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        texture.set_editor_property('never_stream', True)
        texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        library.set_metadata_tag(texture, 'PaxMeshyTaskId', records[name]['sourceTaskId'])
        library.set_metadata_tag(texture, 'PaxUiSourceSHA256', records[name]['sha256'])
        verify(texture, SIZES[name])
        if not library.save_loaded_asset(texture, False):
            raise ValueError(f'Could not save staged texture {name}')

    imported = []
    for name, size in SIZES.items():
        final = f'{DESTINATION}/{name}'
        if not library.rename_asset(f'{stage}/{name}', final):
            raise ValueError(f'Could not promote {name}')
        texture = library.load_asset(final)
        verify(texture, size)
        if library.get_metadata_tag(texture, 'PaxUiSourceSHA256') != records[name]['sha256']:
            raise ValueError(f'The promoted texture lost its provenance: {name}')
        if not library.save_loaded_asset(texture, False):
            raise ValueError(f'Could not save promoted texture {name}')
        imported.append({'package': final, 'size': list(size), 'sourceTaskId': records[name]['sourceTaskId']})
    result = {'pass': True, 'sourceReceiptSha256': sha(source), 'packages': imported, 'staging': stage}
    evidence.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    unreal.log(f'Pax Meshy UI imported {len(imported)} textures.')


if __name__ == '__main__':
    run()
