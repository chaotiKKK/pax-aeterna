"""Import the closed Sector Survival FBX/WAV source bundle and author its Niagara systems."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import re
import sys
import wave

import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
SOURCE = PROJECT / 'Assets/Survival'
DESTINATION = '/Game/Pax/Survival'
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MATERIALS = unreal.MaterialEditingLibrary
STATIC = (unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
          or unreal.get_default_object(unreal.StaticMeshEditorSubsystem))
SKELETAL = unreal.SkeletalMeshEditorSubsystem
TAG = 'PaxSurvivalSource'
PALETTE_USAGE = {'used_with_skeletal_mesh': True, 'used_with_instanced_static_meshes': True}
ANIMATION_ROOT_FORMAT = 'pax-fbx-ref-root-scale-v1'


def require(condition, message: str):
    if not condition:
        raise RuntimeError(message)


def digest(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def signature(data) -> str:
    raw = json.dumps(data, sort_keys=True, separators=(',', ':'), ensure_ascii=True).encode('ascii')
    return hashlib.sha256(raw).hexdigest()


def json_data(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def file_from(root: Path, name: str, expected: str) -> Path:
    require(re.fullmatch(r'[A-Za-z0-9_]+\.(fbx|blend|wav)', name), f'Unrecognized source filename {name!r}')
    path = root / name
    require(path.is_file() and not path.is_symlink() and digest(path) == expected, f'Source SHA mismatch: {path}')
    return path


def properties(obj, **values):
    for key, value in values.items():
        obj.set_editor_property(key, value)
    return obj


def load(path: str, expected, key: str):
    if not ASSETS.does_asset_exist(path):
        return None
    asset = ASSETS.load_asset(path)
    require(isinstance(asset, expected) and ASSETS.get_metadata_tag(asset, TAG) == key,
            f'Existing content at {path} has different provenance or type')
    return asset


def save(asset, key: str):
    ASSETS.set_metadata_tag(asset, TAG, key)
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), f'Could not save {asset.get_path_name()}')
    return asset


def create(name, directory, cls, factory):
    asset = TOOLS.create_asset(name, directory, cls, factory)
    require(isinstance(asset, cls), f'Cannot create {directory}/{name}')
    return asset


def import_task(source, name, directory, factory, options=None):
    task = properties(unreal.AssetImportTask(), filename=str(source), destination_path=directory,
                      destination_name=name, factory=factory, replace_existing=False, automated=True, save=False)
    if options is not None:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    expected = f'{directory}/{name}.{name}'
    paths = list(task.get_editor_property('imported_object_paths'))
    require(expected in paths, f'Expected {expected}; imported {paths}')
    asset = ASSETS.load_asset(expected)
    require(asset is not None, f'Could not load new asset {expected}')
    return asset


def constant(material, value):
    node = MATERIALS.create_material_expression(material, unreal.MaterialExpressionConstant, 0, 0)
    return properties(node, r=float(value))


def color_constant(material, value):
    node = MATERIALS.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, 0, 0)
    return properties(node, constant=unreal.LinearColor(*value, 1.))


def connect(node, prop, output=''):
    require(MATERIALS.connect_material_property(node, output, getattr(unreal.MaterialProperty, 'MP_'+prop)),
            f'Could not connect material {prop}')


def palette_material(name, values):
    directory = DESTINATION+'/Materials'
    fingerprint = signature(['palette-v2', values, PALETTE_USAGE])
    asset = load(f'{directory}/{name}.{name}', unreal.Material, fingerprint)
    if asset:
        return asset
    asset = create(name, directory, unreal.Material, unreal.MaterialFactoryNew())
    properties(asset, **PALETTE_USAGE)
    rgb, metal, rough, emissive = values
    connect(color_constant(asset, rgb), 'BASE_COLOR')
    connect(constant(asset, metal), 'METALLIC')
    connect(constant(asset, rough), 'ROUGHNESS')
    if emissive > 0:
        connect(color_constant(asset, [x*emissive for x in rgb]), 'EMISSIVE_COLOR')
    MATERIALS.recompile_material(asset)
    return save(asset, fingerprint)


def fbx_options(kind, skeleton=None):
    options = properties(unreal.FbxImportUI(), automated_import_should_detect_type=False,
                         import_mesh=kind!='Animation', import_as_skeletal=kind!='Static',
                         import_animations=kind=='Animation', import_materials=False, import_textures=False,
                         create_physics_asset=False)
    type_name = {'Static':'FBXIT_STATIC_MESH','Skeletal':'FBXIT_SKELETAL_MESH','Animation':'FBXIT_ANIMATION'}[kind]
    options.set_editor_property('mesh_type_to_import', getattr(unreal.FBXImportType, type_name))
    if kind=='Static':
        data = properties(unreal.FbxStaticMeshImportData(), combine_meshes=True,
                          generate_lightmap_u_vs=False, auto_generate_collision=False, remove_degenerates=False,
                          normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                          convert_scene=True, convert_scene_unit=True, import_uniform_scale=1.)
        options.set_editor_property('static_mesh_import_data', data)
    elif kind=='Skeletal':
        data = properties(unreal.FbxSkeletalMeshImportData(), import_morph_targets=False,
                          normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                          convert_scene=True, convert_scene_unit=True, import_uniform_scale=1.)
        options.set_editor_property('skeletal_mesh_import_data', data)
    else:
        options.set_editor_property('skeleton', skeleton)
        data = properties(unreal.FbxAnimSequenceImportData(), use_default_sample_rate=True,
                          convert_scene=True, convert_scene_unit=True, import_uniform_scale=1.)
        options.set_editor_property('anim_sequence_import_data', data)
    return options


def apply_slots(asset, data, palette, is_skeletal):
    property_name='materials' if is_skeletal else 'static_materials'
    slots=list(asset.get_editor_property(property_name))
    known=set(data['materials'])
    require(len(slots) >= len(known), f'Material slots missing from {asset.get_path_name()}: {len(slots)}')
    applied=set()
    for slot in slots:
        source=str(slot.get_editor_property('imported_material_slot_name'))
        if source in palette:
            slot.set_editor_property('material_interface', palette[source])
            applied.add(source)
    require(known <= applied, f'Material remap unresolved for {asset.get_path_name()}: {sorted(known-applied)}')
    asset.set_editor_property(property_name, slots)


def import_mesh(folder, name, lods, directory, palette, is_skeletal=False):
    kind, cls, subsystem = ('Skeletal', unreal.SkeletalMesh, SKELETAL) if is_skeletal else ('Static', unreal.StaticMesh, STATIC)
    expected=f'{directory}/{name}.{name}'
    key=signature(lods)
    mesh=load(expected, cls, key)
    if mesh is None:
        mesh=import_task(folder/lods[0]['file'], name, directory, unreal.FbxFactory(), fbx_options(kind))
        require(isinstance(mesh, cls), f'{expected} has the wrong mesh class')
        for index, lod in enumerate(lods[1:], 1):
            require(subsystem.import_lod(mesh, index, str(folder/lod['file'])) == index,
                    f'Import failed for custom LOD {index} on {expected}')
        apply_slots(mesh, lods[0], palette, is_skeletal)
        if is_skeletal:
            skeleton = mesh.get_editor_property('skeleton')
            require(isinstance(skeleton, unreal.Skeleton), f'Skeletal import has no rig: {expected}')
            save(skeleton, key)
        save(mesh, key)
    require(subsystem.get_lod_count(mesh) == 3, f'Expected three imported LODs: {expected}')
    return mesh


def normalize_fbx_root_scale(animation, mesh):
    unreal.load_module('AnimationBlueprintLibrary')
    library=unreal.AnimationLibrary
    component=unreal.new_object(unreal.SkeletalMeshComponent)
    component.set_skeletal_mesh_asset(mesh)
    root=component.get_bone_name(0)
    reference=component.get_ref_pose_transform(0).scale3d
    count=library.get_num_keys(animation)
    require(count >= 2, f'No animation key roster: {animation.get_name()}')

    def coordinates(vector):
        return (float(vector.x),float(vector.y),float(vector.z))

    def matches(scale, expected):
        return all(abs(x-y)<.001 for x,y in zip(coordinates(scale),coordinates(expected)))

    def sample(frame):
        return library.get_bone_pose_for_frame(animation,root,frame,False)

    original=[sample(frame) for frame in range(count)]
    if all(matches(pose.scale3d,reference) for pose in original):
        return 0
    require(all(abs(axis-100.)<.01 for axis in coordinates(reference))
            and all(matches(pose.scale3d,unreal.Vector(1.,1.,1.)) for pose in original),
            f'Unexpected FBX animation root scale: {animation.get_name()}')
    model=animation.get_editor_property('data_model_interface')
    model_type=model.get_class().get_name()
    if model_type=='AnimationSequencerDataModel':
        unreal.load_module('AnimationData')
        controller=unreal.new_object(unreal.AnimSequencerController)
    elif model_type=='AnimDataModel':
        unreal.load_module('AnimationDataController')
        controller=unreal.new_object(unreal.AnimDataController)
    else:
        raise RuntimeError(f'Unsupported Unreal animation data model: {model_type}')
    controller.set_model(model)
    if root not in library.get_animation_track_names(animation):
        require(controller.add_bone_curve(root,False), f'Cannot add FBX root track to {animation.get_name()}')
    require(controller.set_bone_track_keys(root,[pose.translation for pose in original],
                [pose.rotation for pose in original],[reference]*count,False),
            f'Cannot reconcile FBX root track units for {animation.get_name()}')
    for frame, previous in enumerate(original):
        corrected=sample(frame)
        require(matches(corrected.scale3d,reference) and matches(corrected.translation,previous.translation)
                and abs(sum(float(getattr(previous.rotation,axis))*float(getattr(corrected.rotation,axis)) for axis in 'xyzw'))>.9999,
                f'Animation root scale or native pose drifted at frame {frame}: {animation.get_name()}')
    return count


def import_animation(folder, row, mesh, dir_):
    skeleton=mesh.get_editor_property('skeleton')
    name=row['name']; key=signature([ANIMATION_ROOT_FORMAT,row['sha256']])
    asset=load(f'{dir_}/{name}.{name}', unreal.AnimSequence, key)
    if asset is None:
        asset=import_task(folder/row['file'],name,dir_,unreal.FbxFactory(),fbx_options('Animation', skeleton))
        require(isinstance(asset, unreal.AnimSequence), f'{name} did not import as animation sequence')
        normalize_fbx_root_scale(asset, mesh)
        save(asset, key)
    duration=float(asset.get_editor_property('sequence_length'))
    require(abs(duration-row['seconds']) <= .08, f'Clip duration {duration} does not match {row["seconds"]}: {name}')
    require(asset.get_editor_property('skeleton') == skeleton, f'Animation skeleton differs: {name}')
    return dict(path=asset.get_path_name(),seconds=duration)


def import_audio(folder, manifest):
    rows=[]
    for row in manifest['clips']:
        name=row['name']; key=row['sha256']; directory=DESTINATION+'/Audio'
        asset=load(f'{directory}/{name}.{name}', unreal.SoundWave, key)
        if asset is None:
            factory=properties(unreal.SoundFactory(), auto_create_cue=False)
            asset=import_task(folder/row['file'],name,directory,factory)
            require(isinstance(asset,unreal.SoundWave), f'{name} is not a SoundWave')
            properties(asset, looping=False)
            save(asset, key)
        duration=float(asset.get_editor_property('duration'))
        require(abs(duration-row['durationSeconds']) < .003, f'WAV duration mismatch: {name}')
        rows.append(dict(path=asset.get_path_name(), seconds=duration, peakDbfs=row['peakDbfs']))
    return rows


def check_sources(catalog, geometry, audio, mesh_folder, audio_folder):
    require(geometry['schema']=='pax-survival-geometry-v1' and geometry['catalogSha256']==digest(SOURCE/'catalog.json'),
            'FBX source bundle belongs to a different asset catalogue')
    require(audio['schema']=='pax-survival-audio-v1' and audio['sampleRate']==48000, 'Sound source bundle is invalid')
    expected_players={'SM_Survival_'+row['key'] for row in catalog['players']}
    expected_names=set(expected_players)
    for category,prefix in (('enemies','Enemy'),('weapons','Weapon'),('props','Prop')):
        expected_names.update(f'SM_Survival_{prefix}_{row["key"]}' for row in catalog[category])
    rows=geometry['meshes']; policy=catalog['meshPolicy']
    require({row['name'] for row in rows}==expected_names and len(rows)==len(expected_names), 'Missing or repeated mesh sources')
    limits={'Players':'playerLodTriangles','Enemies':'enemyLodTriangles','Weapons':'weaponLodTriangles','Props':'propLodTriangles'}
    for row in rows:
        is_player=row['name'] in expected_players
        require((row['category']=='Players')==is_player and row['category'] in limits, 'Unexpected target category')
        use=policy[limits[row['category']]]
        rigged=is_player or row['category']=='Enemies'
        require(bool(row['skeletalLods'])==rigged and len(row['lods'])==3, 'Mesh rig/LOD roster differs')
        require(not rigged or len(row['skeletalLods'])==policy['enemySkeletalLods'], f'Missing skeletal LODs: {row["name"]}')
        for lods in [row['lods'],row['skeletalLods']]:
            for index, lod in enumerate(lods):
                file_from(mesh_folder,lod['file'],lod['sha256'])
                require(0 < lod['triangles'] <= use[index] and lod['uv']==['UV0'], f"Bad geometry policy: {lod['file']}")
                require(all(.025<value<6. for value in lod['dimensionsMetres']), f"Unexpected size: {lod['file']}")
        if is_player:
            file_from(mesh_folder,row['source'],row['sourceSha256'])
            require({item['name'].rsplit('_',1)[1] for item in row['animations']}=={'Idle','Move'}, 'Missing rig animations')
            for clip in row['animations']:
                file_from(mesh_folder,clip['file'],clip['sha256'])
        elif row['category']=='Enemies':
            file_from(mesh_folder,row['source'],row['sourceSha256'])
            require({item['name'].rsplit('_',1)[1] for item in row['animations']}==set(policy['enemyAnimations']),
                    f'Missing enemy motion clips: {row["name"]}')
            for clip in row['animations']:
                require(clip['name']==f'AN_Survival_Enemy_{row["name"].removeprefix("SM_Survival_Enemy_")}_{clip["name"].rsplit("_",1)[1]}',
                        f'Unexpected enemy clip name: {clip["name"]}')
                file_from(mesh_folder,clip['file'],clip['sha256'])
    expected_audio={(row['id'],row['key'],phase) for row in catalog['weapons'] for phase in ('Fire','Hit')}
    require({(row['weaponId'],row['weaponKey'],row['phase']) for row in audio['clips']}==expected_audio
            and len(audio['clips'])==len(expected_audio), 'Missing or repeated weapon cues')
    for row in audio['clips']:
        source=file_from(audio_folder,row['file'],row['sha256'])
        require(row['peakDbfs'] <= catalog['audioPolicy']['peakMaxDbfs'] and not row['loop'], f'Over-level cue {source}')
        with wave.open(str(source),'rb') as stream:
            require((stream.getnchannels(),stream.getsampwidth(),stream.getframerate(),stream.getnframes())
                    == (1,2,48000,row['frames']), f'PCM header differs: {source}')


def main():
    receipt=Path(os.environ['PAX_SURVIVAL_IMPORT_OUTPUT'])
    require(receipt.is_absolute() and receipt.suffix=='.json' and not receipt.exists(), 'Use a new absolute import receipt')
    mesh_folder=(SOURCE/'Models').resolve()
    audio_folder=(SOURCE/'Audio').resolve()
    catalog=json_data(SOURCE/'catalog.json'); geometry=json_data(mesh_folder/'manifest.json'); audio=json_data(audio_folder/'manifest.json')
    check_sources(catalog,geometry,audio,mesh_folder,audio_folder)
    sys.path.insert(0,str(PROJECT/'Tools/unreal/Import'))
    import pax_survival_niagara as niagara
    niagara.preflight()
    palette={'M_Survival_'+key:palette_material('M_Survival_'+key,values) for key,values in geometry['palette'].items()}
    models=[]
    for row in geometry['meshes']:
        directory=f"{DESTINATION}/Models/{row['category']}"
        static=import_mesh(mesh_folder,row['name'],row['lods'],directory,palette)
        result={'mesh':static.get_path_name(),'lods':STATIC.get_lod_count(static),'triangles':[x['triangles'] for x in row['lods']]}
        if row['skeletalLods']:
            sk=import_mesh(mesh_folder,row['skeletalName'],row['skeletalLods'],directory,palette,True)
            result.update(skeletal=sk.get_path_name(),skeletalLods=SKELETAL.get_lod_count(sk),
                          animations=[import_animation(mesh_folder,clip,sk,directory) for clip in row['animations']])
        models.append(result)
    sounds=import_audio(audio_folder,audio)
    effects=niagara.build(DESTINATION,catalog['vfxPolicy'])
    receipt.parent.mkdir(parents=True,exist_ok=True)
    receipt.write_text(json.dumps({'schema':'pax-survival-unreal-import-v1','catalogSha256':digest(SOURCE/'catalog.json'),
        'geometryManifestSha256':digest(mesh_folder/'manifest.json'),'audioManifestSha256':digest(audio_folder/'manifest.json'),
        'models':models,'sounds':sounds,'effects':effects,'valid':True},indent=2)+'\n',encoding='utf-8')
    print(f'Pax Survival imported {len(models)} meshes, {sum(len(row.get("animations", ())) for row in models)} motion clips, '
          f'{len(sounds)} sounds, {len(effects)} Niagara assets')


if __name__ == '__main__':
    main()
