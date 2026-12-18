"""Verify the campaign Niagara library is loadable from the registry and present on disk."""
import os
import sys

import unreal

FOLDER = '/Game/Pax/VFX'
PROJECT = os.path.dirname(unreal.Paths.project_dir())
TAG = 'PaxCampaignSource'

EXPECTED = {
    'NS_Campaign_Explosion': unreal.NiagaraSystem,
    'NS_Campaign_Explosion_Kinetic': unreal.NiagaraSystem,
    'NS_Campaign_Explosion_Energy': unreal.NiagaraSystem,
    'NS_Campaign_Explosion_Plasma': unreal.NiagaraSystem,
    'NS_Campaign_Explosion_Torpedo': unreal.NiagaraSystem,
    'NS_Campaign_Impact': unreal.NiagaraSystem,
    'NS_Campaign_ShieldImpact': unreal.NiagaraSystem,
    'NS_Campaign_Engine': unreal.NiagaraSystem,
    'NS_Title_HullRupture': unreal.NiagaraSystem,
    'NET_Campaign_LocalCombat': unreal.NiagaraEffectType,
    'M_CampaignFX_Flash': unreal.Material,
    'M_CampaignFX_Spark': unreal.Material,
    'M_CampaignFX_Ring': unreal.Material,
    'M_CampaignFX_Needle': unreal.Material,
}

failed = []
for name, kind in EXPECTED.items():
    path = f'{FOLDER}/{name}.{name}'
    package = os.path.join(PROJECT, 'Content/Pax/VFX', name + '.uasset')
    on_disk = os.path.isfile(package)
    in_registry = unreal.EditorAssetLibrary.does_asset_exist(path)
    asset = unreal.EditorAssetLibrary.load_asset(path) if in_registry else None
    provenance = unreal.EditorAssetLibrary.get_metadata_tag(asset, TAG) if asset else ''
    ok = on_disk and isinstance(asset, kind) and bool(provenance)
    if not ok:
        failed.append(name)
    print(f'PAXVERIFY {name} disk={on_disk} registry={in_registry} class={asset.get_class().get_name() if asset else None} '
          f'provenance={bool(provenance)} bytes={os.path.getsize(package) if on_disk else 0}')

# The kill palette is part of the authored recipe fingerprint, so a matching
# provenance tag proves which colours are actually baked into each system.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pax_campaign_niagara as generator

# Sprite materials are fingerprinted as well, so a matching tag proves the
# authored assets carry the current emissive boost (4.5x instead of 9x).
for form in ('Flash', 'Spark', 'Ring', 'Needle'):
    name = 'M_CampaignFX_' + form
    path = f'{FOLDER}/{name}.{name}'
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    tag = unreal.EditorAssetLibrary.get_metadata_tag(asset, TAG) if asset else ''
    matches = tag == generator.sprite_material_key(form)
    if not matches:
        failed.append(name + '-material-recipe')
    print(f'PAXMATERIAL {name} tag_match={matches}')
print(f'PAXEMISSIVE hdr_boost={generator.HDR_EMISSIVE_BOOST}')
if generator.HDR_EMISSIVE_BOOST > 5.:
    failed.append('emissive-boost-too-high')

palettes = []
near_palettes = {}
near_ok = True
for name, specs, _ in generator.recipes():
    if name == 'NS_Title_HullRupture':
        path = f'{FOLDER}/{name}.{name}'
        title = unreal.EditorAssetLibrary.load_asset(path)
        tag = unreal.EditorAssetLibrary.get_metadata_tag(title, TAG) if title else ''
        matches = tag == generator.fingerprint(['campaign-particles-v1', name, specs])
        if not matches:
            failed.append(name + '-recipe')
        print(f'PAXVERIFY {name} recipe_match={matches}')
        continue
    if not name.startswith('NS_Campaign_Explosion'):
        continue
    path = f'{FOLDER}/{name}.{name}'
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    tag = unreal.EditorAssetLibrary.get_metadata_tag(asset, TAG) if asset else ''
    colors = [spec['color'] for spec in specs]
    matches = tag == generator.fingerprint(['campaign-particles-v1', name, specs])
    # The near size tier is the same family at a smaller authored bloom, so it must
    # repeat its base palette exactly; only the families have to be mutually distinct.
    if name.endswith('_Near'):
        base = name[:-len('_Near')]
        same = near_palettes.get(base) == tuple(colors)
        near_ok = near_ok and same
        if not same:
            failed.append(name + '-palette-drift')
    else:
        palettes.append(tuple(colors))
        near_palettes[name] = tuple(colors)
    if not matches:
        failed.append(name + '-palette')
    print(f'PAXPALETTE {name} tag_match={matches} colors={colors}')
distinct = len(set(palettes)) == len(palettes) == 5 and near_ok
print('PAXPALETTE distinct_families', distinct)
if not distinct:
    failed.append('palette-duplicate')

print('PAXVERIFY result', 'valid' if not failed else f'missing={failed}')
if failed:
    raise RuntimeError('Campaign Niagara library incomplete: ' + ','.join(failed))
