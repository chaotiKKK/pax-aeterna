"""Prepared UE5.8 user-asset stage/admission pipeline. Coordinator launches UE.

No engine is launched by this file. Environment: PAX_USER_SPACE_PLAN,
PAX_USER_SPACE_MODE=stage|validate-stage|admit|audit-admitted, PAX_USER_NORMALIZATION_RECEIPT_SHA256,
and (admit only) PAX_USER_STAGE_RECEIPT_SHA256. Existing paths are never replaced.
The plan and output receipts are outside Content. A failed run retains its new
staging assets for inspection and reports failure; it never cleans other work.
"""
from pathlib import Path
import datetime
import hashlib
import importlib.util
import json
import math
import os
import re
import sys
import wave

import unreal


SCRIPT = Path(__file__).resolve()
PROJECT = SCRIPT.parents[3]
AUDIT = PROJECT / "Saved/QualityUpgrade/user-assets-20261117"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MESH = None  # Resolve only after the coordinator's full editor startup.
REGISTRY = unreal.AssetRegistryHelpers.get_asset_registry()
RUN_CONTEXT = {}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def write_new(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(value, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def tree_hashes(folder):
    folder = Path(folder)
    return {str(path.resolve()): {"size": path.stat().st_size, "sha256": sha(path)} for path in sorted(folder.rglob("*")) if path.is_file()} if folder.exists() else {}


def cook_scope(plan):
    path = PROJECT / "Config/DefaultGame.ini"
    directories = re.findall(r'^\+?DirectoriesToAlwaysCook\s*=\s*\(Path="([^"]+)"\)', path.read_text(encoding="utf-8-sig"), re.MULTILINE)
    covered = any(plan["canonical_root"] == root or plan["canonical_root"].startswith(root.rstrip("/") + "/") for root in directories)
    return {"config_file": str(path), "config_sha256": sha(path), "directories": directories, "canonical_covered": covered, "evidence_limit": "Configured always-cook coverage only; not proof of an actual cooked package or audible playback."}


def unchanged(before):
    return all(Path(path).is_file() and Path(path).stat().st_size == item["size"] and sha(path) == item["sha256"] for path, item in before.items())


def game_disk(package):
    require(package.startswith("/Game/") and ".." not in package.split("/"), "Invalid /Game package path")
    return PROJECT / "Content" / package.removeprefix("/Game/")


def object_path(package):
    return package + "." + package.rsplit("/", 1)[-1]


def load_json_pinned(path, expected):
    path = Path(path)
    require(re.fullmatch(r"[0-9a-f]{64}", expected or "") is not None, "An explicit SHA256 is required before UE writes: " + str(path))
    require(sha(path) == expected, "Input receipt hash changed: " + str(path))
    return json.loads(path.read_text(encoding="utf-8"))


def normalized_inputs(plan):
    path = Path(plan["normalization_receipt"])
    expected = os.environ.get("PAX_USER_NORMALIZATION_RECEIPT_SHA256") or plan.get("normalization_receipt_sha256")
    data = load_json_pinned(path, expected)
    require(data["mode"] == "normalization" and data["core_normalization_applied"] and data["sealed_source_stat_and_sha256_unchanged"], "Normalization has not completed successfully")
    require(data["source_manifest_sha256"] == plan["source_manifest_sha256"], "Normalization used a different original package")
    root = path.parent.resolve()
    records = data["files_excluding_this_receipt"]
    expected_files = {r["path"] for r in records} | {path.name}
    require({p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()} == expected_files, "Normalized output is not a closed file roster")
    for record in records:
        file = root / record["path"]
        require(file.resolve().is_relative_to(root) and file.stat().st_size == record["size_bytes"] and sha(file) == record["sha256"], "Normalized payload hash/size mismatch: " + str(file))
    return data, expected, tree_hashes(root)


def original_package(plan):
    root = Path(plan["source_package"])
    manifest = load_json_pinned(root / "manifest.json", plan["source_manifest_sha256"])
    expected_files = {f["path"] for f in manifest["files"]} | {"manifest.json", "package-verification-receipt.json"}
    require({p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()} == expected_files, "Original source package roster changed")
    for file in manifest["files"]:
        require(sha(root / file["path"]) == file["sha256"], "Original source package payload changed")
    return tree_hashes(root)


def texture_kind(binding):
    return "SRGB" if binding["srgb"] else "Normal" if binding["semantic"].lower().endswith("normaltexture") else "Linear"


def material_index(entry):
    match = re.search(r"_M([0-9]+)_", entry["slot_name"])
    require(match is not None, "Material pool index absent from normalized slot alias")
    index = int(match.group(1))
    declared = entry["source_gltf_material_index"]
    require(declared == index or declared is None and entry.get("explicit_implicit_gltf_default"), "Material source/pool index mismatch")
    return index


def preflight(plan):
    original = original_package(plan)
    normalized, normalization_hash, normalized_hashes = normalized_inputs(plan)
    meshes, materials, textures = [], {}, {}
    norm_root = Path(plan["normalization_receipt"]).parent.resolve()
    sys.path.insert(0, str(PROJECT / "Tools/blender"))
    from inspect_fbx import inspect
    for source in normalized["sources"]:
        source_id = source["source_id"]
        require(re.fullmatch(r"[A-Za-z0-9_]+", source_id), "Unsafe source ID")
        for role in source["roles"]:
            name = role["role"]
            material_file = Path(role["material_json"])
            require(material_file.resolve().is_relative_to(norm_root) and sha(material_file) == role["material_json_sha256"], "Role material JSON changed")
            material_data = json.loads(material_file.read_text(encoding="utf-8"))
            slots = material_data["materials"]
            require([slot["slot_index"] for slot in slots] == list(range(len(slots))), "Noncontiguous material slots")
            if name == "ISS":
                require(set(range(35)).issubset({slot["source_gltf_material_index"] for slot in slots}), "An original ISS material was dropped")
                require(len(slots) == 36 and sum(slot.get("explicit_implicit_gltf_default", False) for slot in slots) == 1, "ISS must preserve35 declared slots plus its approved explicit implicit default")
            slot_keys = []
            texture_records = {(t["image_index"], t["srgb"]): t for t in material_data["texture_files"]}
            for entry in slots:
                index = material_index(entry)
                key = (source_id, index)
                specification = {"source_id": source_id, "index": index, "name": f"M_User_{source_id}_M{index:02d}", "entry": entry, "relative": f"Materials/M_User_{source_id}_M{index:02d}"}
                require(key not in materials or materials[key] == specification, "Conflicting material definitions across role files")
                materials[key] = specification
                slot_keys.append(key)
                for binding in entry["texture_bindings"]:
                    record = texture_records[(binding["image_index"], binding["srgb"])]
                    file = Path(binding["file"])
                    require(file.resolve().is_relative_to(norm_root) and str(file) == record["file"] and sha(file) == record["sha256"], "Texture binding is not its sealed normalized file")
                    kind = texture_kind(binding)
                    texture_key = (source_id, binding["image_index"], kind)
                    texture = {"source_id": source_id, "image_index": binding["image_index"], "variant": kind, "relative": f"Textures/T_User_{source_id}_I{binding['image_index']:02d}_{kind}", "file": str(file), "sha256": record["sha256"], "dimensions": record["dimensions"], "sampler": binding.get("sampler", {})}
                    require(texture_key not in textures or textures[texture_key] == texture, "One source image needs conflicting sampler variants; do not silently merge")
                    textures[texture_key] = texture
            require(len(role["lods"]) == 3, "Each role requires exactly three exported FBXs")
            for level, lod in enumerate(role["lods"]):
                file = Path(lod["fbx"])
                require(file.resolve().is_relative_to(norm_root) and sha(file) == lod["fbx_sha256"] and lod["level"] == level, "LOD path/hash/index mismatch")
                actual = inspect(file)
                require(len(actual["meshes"]) == 1 and actual["meshes"][0]["triangles"] == lod["mesh"]["triangles"] <= lod["triangle_max"], "Binary FBX geometry budget mismatch")
                require(math.isclose(actual["global_settings"].get("UnitScaleFactor", 0), 100, abs_tol=.001), "FBX unit declaration is not100cm")
            meshes.append({"role": name, "relative": f"Meshes/SM_User_{name}", "source_id": source_id, "data": role, "slot_keys": slot_keys, "slot_aliases": [slot["slot_name"] for slot in slots]})
    require(len(meshes) == 9 and {m["role"] for m in meshes} == set(plan["required_roles"]), "Expected exact nine normalized roles")
    audio_path = Path(plan["audio_receipt"])
    audio = load_json_pinned(audio_path, plan["audio_receipt_sha256"])
    require(audio["sourcePackageManifestSHA256"] == plan["source_manifest_sha256"] and len(audio["clips"]) == 173, "Audio receipt source/count mismatch")
    sounds = []
    wav_set = set()
    for clip in audio["clips"]:
        file = Path(clip["output"])
        ogg = Path(clip["source"])
        require(ogg.resolve().is_relative_to(Path(plan["source_package"]).resolve()) and sha(ogg) == clip["sourceSHA256"], "Audio provenance does not match its original sealed OGG")
        require(file.resolve().is_relative_to(audio_path.parent.resolve()) and sha(file) == clip["outputSHA256"], "WAV source hash/path mismatch")
        require(re.fullmatch(r"S_[A-Za-z0-9_]+", file.stem), "Sound stem must preserve its original valid case")
        relative = f"Audio/{clip['group']}/{file.stem}"
        require(clip["assetPath"] == object_path(plan["canonical_root"] + "/" + relative), "Sound case/path contract changed")
        with wave.open(str(file), "rb") as wav:
            require(wav.getsampwidth() == 2 and wav.getframerate() == 48000 and wav.getnchannels() == clip["channels"] and wav.getnframes() == clip["frames"], "WAV is not its declared48kHz PCM16 source")
        sounds.append({"relative": relative, "file": str(file), "sha256": clip["outputSHA256"], "duration": clip["durationSeconds"], "source": clip})
        wav_set.add(file.resolve())
    require({p.resolve() for p in audio_path.parent.rglob("*.wav")} == wav_set, "Audio WAV roster has extra/missing files")
    require(len({s["relative"] for s in sounds}) == 173, "Sound destination collision")
    branding = plan["branding"]
    load_json_pinned(branding["receipt"], branding["receipt_sha256"])
    logo = Path(branding["source_file"])
    require(sha(logo) == branding["source_sha256"], "User branding source changed")
    header = logo.read_bytes()[:24]
    require(header[:8] == b"\x89PNG\r\n\x1a\n" and [int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")] == branding["dimensions"], "Branding PNG dimensions changed")
    textures[("Branding", 0, "UI")] = {"source_id": "Branding", "image_index": 0, "variant": "UI", "relative": "UI/T_ChaotiKKK_StudioLogo", "file": str(logo), "sha256": branding["source_sha256"], "dimensions": branding["dimensions"], "sampler": {"wrapS": 33071, "wrapT": 33071}}
    branding_paths = [logo, Path(branding["receipt"])]
    result = {"meshes": meshes, "materials": materials, "textures": textures, "sounds": sounds, "normalization_hash": normalization_hash, "original_hashes": original, "normalized_hashes": normalized_hashes, "branding_hashes": {str(p): {"size": p.stat().st_size, "sha256": sha(p)} for p in branding_paths}, "audio_hashes": {str(audio_path): {"size": audio_path.stat().st_size, "sha256": sha(audio_path)}, **{s["file"]: {"size": Path(s["file"]).stat().st_size, "sha256": s["sha256"]} for s in sounds}}}
    if plan.get("stage_recovery"):
        result["stage_recovery"] = recovery_inputs(plan, result)
    if plan.get("canonical_recovery"):
        result["canonical_recovery"] = canonical_recovery_inputs(plan, result)
    return result


def recovery_inputs(plan, inputs):
    """Bind the actual failed graph-builder bytes and proved render-only omissions."""
    policy = plan["stage_recovery"]
    failure = load_json_pinned(policy["failure_receipt"], policy["failure_receipt_sha256"])
    original = load_json_pinned(policy["original_plan"], policy["original_plan_sha256"])
    analysis = load_json_pinned(policy["analysis_receipt"], policy["analysis_receipt_sha256"])
    native = load_json_pinned(policy["native_inspection_receipt"], policy["native_inspection_receipt_sha256"])
    require(failure["plan_sha256"] == policy["original_plan_sha256"] and failure["script_sha256"] == policy["original_graph_builder_script_sha256"], "Failed-stage builder identity differs")
    require(not failure["success"] and not failure["canonical_admission_completed"] and failure["protected_prior_content_unchanged"], "Expected unadmitted, protected-content-preserving failed stage")
    require(failure["material_helper_sha256"] == policy["original_material_helper_sha256"] == sha(SCRIPT.parents[1] / "Materials/build_materials.py"), "Original graph helper changed")
    for key in ("stage_root", "canonical_root", "source_manifest_sha256", "audio_receipt_sha256", "branding", "material_policy", "expectedCanonicalRoster"):
        require(original[key] == plan[key], "Recovery changes original build input: " + key)
    require(failure["normalization_receipt_sha256"] == inputs["normalization_hash"] == analysis["receipt_sha256"] == native["normalization_receipt_sha256"], "Recovery normalization identity mismatch")
    require(failure["audio_receipt_sha256"] == plan["audio_receipt_sha256"] and failure["branding_source_sha256"] == plan["branding"]["source_sha256"] and failure["branding_receipt_sha256"] == plan["branding"]["receipt_sha256"], "Recovery audio/branding input mismatch")
    if not plan.get("canonical_recovery"):
        require(tree_hashes(PROJECT / "Content/Pax") == failure["protected_prior_content_before"] == failure["protected_prior_content_after_failure"], "Prior protected content changed since failed stage")
        require(tree_hashes(game_disk(plan["stage_root"])) == failure["partial_stage_files_retained"] and len(failure["partial_stage_files_retained"]) == 270, "Failed-stage closed270-file snapshot changed")
    require(native["inspection_completed"] and native["protected_content_and_stage_bytes_unchanged"] and not native["errors"], "Actual native inspection was incomplete or changed assets")
    require(native["protected_before"] == native["protected_after"] == {**failure["protected_prior_content_before"], **failure["partial_stage_files_retained"]}, "Native inspection did not observe the pinned failed-stage bytes")
    require(analysis["all_input_hashes_match_before_and_after"] and analysis["file_count"] == len(analysis["files"]) == 27, "Incomplete exact-FBX analysis")
    measured = {(entry["role"], entry["level"]): entry for entry in analysis["files"]}
    native_by_role = {row["role"]: row for row in native["assets"]}
    require(len(measured) == 27 and set(native_by_role) == {mesh["role"] for mesh in inputs["meshes"]} and len(native["assets"]) == 9, "Recovery role/LOD roster differs")
    for mesh in inputs["meshes"]:
        row = native_by_role[mesh["role"]]
        require(row["render_lod_count"] == row["source_model_count"] == len(row["lods"]) == 3, "Recovery requires three actual source/render LODs")
        derived = []
        for level, lod in enumerate(mesh["data"]["lods"]):
            entry = measured[(mesh["role"], level)]
            source, duplicates = lod["mesh"]["triangles"], entry["exact_duplicate_corner_positions"]
            require(entry["file"] == lod["fbx"] and entry["sha256"] == lod["fbx_sha256"] and entry["triangles"] == entry["source_triangles"] == source, "FBX derivation path/hash/count mismatch")
            require(0 <= duplicates < source and duplicates == entry["float32_duplicate_corner_positions"] == entry["centimetres_float32_duplicate_corner_positions"], "Unproved floating-point corner collapse")
            expected = source - duplicates
            require(expected == entry["expected_render_triangles_if_only_exact_duplicate_corners_skipped"] == entry["expected_render_triangles_if_only_cm_float32_duplicate_corners_skipped"], "FBX render-count derivation differs")
            require(row["lods"][level]["level"] == level and row["lods"][level]["render_triangles"] == expected and row["expected_triangles"][level] == source, "Native counts do not exactly confirm duplicate-corner-only omissions")
            derived.append({"level": level, "rawSourceTriangles": source, "exactDuplicateCornerOmissions": duplicates, "expectedRenderTriangles": expected, "sourceFBXSHA256": entry["sha256"], "analysisSHA256": policy["analysis_receipt_sha256"], "nativeInspectionSHA256": policy["native_inspection_receipt_sha256"], "observedSourceDescriptionTriangles": row["lods"][level].get("source_description", {}).get("triangles")})
        mesh["render_triangle_derivation"] = derived
    paths = [Path(policy[key]) for key in ("failure_receipt", "original_plan", "analysis_receipt", "native_inspection_receipt")]
    return {"failure": failure, "policy": policy, "hashes": {str(path): {"size": path.stat().st_size, "sha256": sha(path)} for path in paths}, "material_graph_provenance": {"originalGraphBuilderScriptSHA256": failure["script_sha256"], "originalMaterialHelperSHA256": failure["material_helper_sha256"], "originalFailedReceiptSHA256": policy["failure_receipt_sha256"], "basis": "Exact byte identity to the actual saved original graph-builder run; all270 type-specific native asset audits are repeated. No reimport, graph reconstruction or asset save during validate-stage.", "nativeGraphNodeValuesReenumerated": False, "ownShaderValidityTested": False, "materialDerivationsFabricated": False}}


def canonical_recovery_inputs(plan, inputs):
    policy = plan["canonical_recovery"]
    failure = load_json_pinned(policy["admission_failure_receipt"], policy["admission_failure_receipt_sha256"])
    validated = load_json_pinned(policy["successful_stage_receipt"], policy["successful_stage_receipt_sha256"])
    snapshot = load_json_pinned(policy["canonical_snapshot"], policy["canonical_snapshot_sha256"])
    original_plan = load_json_pinned(policy["original_admission_plan"], policy["original_admission_plan_sha256"])
    require(failure["mode"] == "admit" and not failure["success"] and not failure["canonical_admission_completed"] and failure["protected_prior_content_unchanged"], "Expected the actual protected-content-preserving admission failure")
    require(validated["success"] and validated["stage_valid"] and validated["mode"] == "validate-stage", "Pinned stage validation did not succeed")
    require(failure["plan_sha256"] == validated["plan_sha256"] == policy["original_admission_plan_sha256"] and failure["script_sha256"] == validated["script_sha256"] == policy["original_admission_script_sha256"], "Original validate/admit identity differs")
    for key in ("stage_root", "canonical_root", "source_manifest_sha256", "audio_receipt_sha256", "branding", "material_policy", "stage_recovery", "expectedCanonicalRoster"):
        require(original_plan[key] == plan[key], "Canonical completion changes original build input: " + key)
    for key, expected in (("normalization_receipt_sha256", inputs["normalization_hash"]), ("audio_receipt_sha256", plan["audio_receipt_sha256"]), ("branding_source_sha256", plan["branding"]["source_sha256"]), ("branding_receipt_sha256", plan["branding"]["receipt_sha256"]), ("material_helper_sha256", sha(SCRIPT.parents[1] / "Materials/build_materials.py"))):
        require(failure[key] == validated[key] == expected, "Canonical origin input mismatch: " + key)
    require(snapshot["failure_receipt_sha256"] == policy["admission_failure_receipt_sha256"] and snapshot["original_stage_validation_receipt_sha256"] == policy["successful_stage_receipt_sha256"], "Canonical snapshot origin differs")
    require(validated["stage_file_sha256"] == inputs["stage_recovery"]["failure"]["partial_stage_files_retained"], "Successful validation did not audit original saved stage")
    require(snapshot["protected_prior_content"] == failure["protected_prior_content_before"] == validated["protected_prior_content_before"] and len(snapshot["protected_prior_content"]) == 302, "Original302-file protection differs")
    require(tree_hashes(PROJECT / "Content/Pax") == snapshot["all_pax_after_failure"] == failure["protected_prior_content_after_failure"], "Saved canonical/prior bytes changed after failed admission")
    expected_files = {str(game_disk(entry["objectPath"].split(".")[0]).with_suffix(".uasset").resolve()) for entry in plan["expectedCanonicalRoster"]}
    require(set(snapshot["canonical_file_sha256"]) == expected_files and len(expected_files) == 270 and tree_hashes(game_disk(plan["canonical_root"])) == snapshot["canonical_file_sha256"], "Canonical270 closed file snapshot differs")
    require(tree_hashes(game_disk(plan["stage_root"])) == snapshot["stage_disk_files"] == failure["partial_stage_files_retained"], "Stage disk state changed after failed admission")
    paths = [Path(policy[key]) for key in ("admission_failure_receipt", "successful_stage_receipt", "canonical_snapshot", "original_admission_plan")]
    return {"policy": policy, "snapshot": snapshot, "successful_stage": validated, "hashes": {str(path): {"size": path.stat().st_size, "sha256": sha(path)} for path in paths}}


def save(asset):
    require(EAL.save_loaded_asset(asset, only_if_is_dirty=False), "Could not save new asset: " + asset.get_path_name())


def import_one(file, package, kind):
    require(not EAL.does_asset_exist(package), "Refusing existing import target: " + package)
    task = unreal.AssetImportTask()
    options = {"filename": str(file), "destination_path": package.rsplit("/", 1)[0], "destination_name": package.rsplit("/", 1)[-1], "replace_existing": False, "automated": True, "save": False}
    if kind == "Mesh":
        # A null factory selects the enabled-by-default Interchange FBX path in
        # UE5.8, which does not honor this classic FbxImportUI contract.
        options["factory"] = unreal.FbxFactory()
        options_ui = unreal.FbxImportUI()
        for name, value in {"import_mesh": True, "import_materials": False, "import_textures": False, "import_as_skeletal": False, "automated_import_should_detect_type": False, "mesh_type_to_import": unreal.FBXImportType.FBXIT_STATIC_MESH}.items():
            options_ui.set_editor_property(name, value)
        data = unreal.FbxStaticMeshImportData()
        for name, value in {"combine_meshes": True, "generate_lightmap_u_vs": False, "auto_generate_collision": False, "remove_degenerates": False, "normal_import_method": unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, "convert_scene": True, "convert_scene_unit": True, "import_uniform_scale": 1.0}.items():
            data.set_editor_property(name, value)
        options_ui.set_editor_property("static_mesh_import_data", data)
        options["options"] = options_ui
    elif kind == "Texture":
        options["factory"] = unreal.TextureFactory()
    elif kind == "SoundWave":
        factory = unreal.SoundFactory()
        factory.set_editor_property("auto_create_cue", False)
        options["factory"] = factory
    for name, value in options.items():
        task.set_editor_property(name, value)
    TOOLS.import_asset_tasks([task])
    paths = [str(path) for path in task.get_editor_property("imported_object_paths")]
    require(len(paths) == 1 and paths[0] == object_path(package), "Unexpected asset import results: " + str(paths))
    asset = EAL.load_asset(paths[0])
    require(asset is not None, "Imported asset failed to load")
    return asset


def graph_helpers():
    path = SCRIPT.parents[1] / "Materials/build_materials.py"
    module_spec = importlib.util.spec_from_file_location("pax_user_graph_helpers", path)
    module = importlib.util.module_from_spec(module_spec)
    module_spec.loader.exec_module(module)
    return module


G = None


def connect(source, target, pin):
    node, output = source if isinstance(source, tuple) else (source, "")
    inputs = [str(name) for name in MEL.get_material_expression_input_names(target)]
    aliases = {"Coordinates": "UVs", "Input": "None", "Exponent": "Exp"}
    requested = aliases.get(pin, pin)
    normalized = lambda value: re.sub(r"[ _]", "", value).lower()
    candidates = [name for name in inputs if normalized(name) == normalized(requested)]
    require(len(candidates) == 1, f"Input pin missing/ambiguous: {pin}, actual={inputs}")
    require(MEL.connect_material_expressions(node, output, target, "" if candidates[0] == "None" else candidates[0]), "Material expression connection failed")


def c3(mat, value):
    return G.expr(mat, "Constant3Vector", constant=unreal.LinearColor(*value, 1))


def uv_for(mat, binding):
    info = binding["texture_info"]
    transform = info.get("extensions", {}).get("KHR_texture_transform", {})
    channel = transform.get("texCoord", info.get("texCoord", 0))
    uv = G.expr(mat, "TextureCoordinate", coordinate_index=int(channel))
    scale = transform.get("scale", [1, 1])
    factor = G.expr(mat, "Constant2Vector", r=float(scale[0]), g=float(scale[1]))
    uv = G.mul(mat, uv, factor)
    if transform.get("rotation", 0):
        rotation = G.expr(mat, "Rotator", center_x=0., center_y=0., speed=float(transform["rotation"]))
        connect(uv, rotation, "Coordinates")
        connect(G.constant(mat, 1), rotation, "Time")
        uv = rotation
    offset = transform.get("offset", [0, 0])
    return G.add(mat, uv, G.expr(mat, "Constant2Vector", r=float(offset[0]), g=float(offset[1])))


def make_material(spec, root, texture_assets, policy):
    package = root + "/" + spec["relative"]
    require(not EAL.does_asset_exist(package), "Existing material target")
    mat = TOOLS.create_asset(spec["name"], package.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    require(isinstance(mat, unreal.Material), "MaterialFactory did not create a direct UMaterial")
    entry = spec["entry"]
    original = entry["source_gltf_material"]
    pbr = entry["effective_pbr_factors"]
    ext = original.get("extensions", {})
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("two_sided", bool(entry["double_sided"]))
    alpha_mode = entry["alpha_mode"]
    require(alpha_mode in ("OPAQUE", "MASK", "BLEND"), "Unsupported source alpha mode")
    mat.set_editor_property("blend_mode", {"OPAQUE": unreal.BlendMode.BLEND_OPAQUE, "MASK": unreal.BlendMode.BLEND_MASKED, "BLEND": unreal.BlendMode.BLEND_TRANSLUCENT}[alpha_mode])
    mat.set_editor_property("opacity_mask_clip_value", float(entry["alpha_cutoff"]))
    binding_by_name = {binding["semantic"].split(".")[-1]: binding for binding in entry["texture_bindings"]}
    samples = {}

    def sample(name):
        if name not in binding_by_name:
            return None
        if name in samples:
            return samples[name]
        binding = binding_by_name[name]
        kind = texture_kind(binding)
        texture = texture_assets[(spec["source_id"], binding["image_index"], kind)]
        sampler = {"SRGB": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "Linear": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "Normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind]
        node = G.expr(mat, "TextureSample", texture=texture, sampler_type=sampler)
        connect(uv_for(mat, binding), node, "Coordinates")
        samples[name] = node
        return node

    base_texture = sample("baseColorTexture")
    base = c3(mat, pbr["baseColorFactor"][:3])
    if base_texture:
        base = G.mul(mat, base, (base_texture, "RGB"))
    alpha = G.constant(mat, pbr["baseColorFactor"][3])
    if base_texture:
        alpha = G.mul(mat, alpha, (base_texture, "A"))
    sun = spec["source_id"] == "Sun"
    derivation = {"source_material": original, "source_alpha_mode": alpha_mode, "source_texture_bindings": entry["texture_bindings"], "direct_UMaterial": True, "fbx_materials_ignored": True, "extensions": {}, "appearance_limit": "Source PBR data is authoritative; UE and glTF renderer BRDFs/transport are not claimed to be pixel-identical."}
    if sun:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        dot = G.expr(mat, "DotProduct")
        connect(base, dot, "A")
        connect(c3(mat, [.2126, .7152, .0722]), dot, "B")
        tint = G.vector(mat, "StarTint", [1, 1, 1])
        brightness = G.scalar(mat, "Brightness", 24)
        simulation = G.scalar(mat, "SimTime", 0)
        sine = G.expr(mat, "Sine", period=16.)
        connect(simulation, sine, "Input")
        modulation = G.add(mat, G.constant(mat, 1), G.mul(mat, G.constant(mat, .02), sine))
        G.prop(mat, G.mul(mat, G.mul(mat, dot, tint), G.mul(mat, brightness, modulation)), "MP_EMISSIVE_COLOR")
        derivation["sun"] = {"source_atlas": "Luminance of linear decoded source RGB", "luminance_weights": [.2126, .7152, .0722], "runtime_parameters": {"StarTint": "Actual stellar temperature tint", "Brightness": 24, "SimTime": "Astronomical simulation days, never GameTime"}, "modulation": "1+0.02*sin(period16 simulation days)", "old_solar_masters_changed": False}
    else:
        G.prop(mat, base, "MP_BASE_COLOR")
        mr = sample("metallicRoughnessTexture")
        metal = G.constant(mat, pbr["metallicFactor"])
        rough = G.constant(mat, pbr["roughnessFactor"])
        if mr:
            metal = G.mul(mat, metal, (mr, "B"))
            rough = G.mul(mat, rough, (mr, "G"))
        G.prop(mat, metal, "MP_METALLIC")
        G.prop(mat, rough, "MP_ROUGHNESS")
        normal = sample("normalTexture")
        if normal:
            scale = float(binding_by_name["normalTexture"]["texture_info"].get("scale", 1))
            vector = G.mul(mat, (normal, "RGB"), c3(mat, [scale, scale, 1]))
            normalized = G.expr(mat, "Normalize")
            connect(vector, normalized, "VectorInput")
            G.prop(mat, normalized, "MP_NORMAL")
        occlusion = sample("occlusionTexture")
        if occlusion:
            strength = float(binding_by_name["occlusionTexture"]["texture_info"].get("strength", 1))
            ao = G.lerp(mat, G.constant(mat, 1), (occlusion, "R"), G.constant(mat, strength))
            G.prop(mat, ao, "MP_AMBIENT_OCCLUSION")
        emissive_factor = entry["emissive_factor"]
        emissive = c3(mat, emissive_factor)
        emissive_texture = sample("emissiveTexture")
        if emissive_texture:
            emissive = G.mul(mat, emissive, (emissive_texture, "RGB"))
        strength = float(ext.get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1))
        emissive = G.mul(mat, emissive, G.constant(mat, strength))
        if "KHR_materials_emissive_strength" in ext:
            derivation["extensions"]["KHR_materials_emissive_strength"] = {"factor": strength, "mapping": "Source emissiveFactor * decoded emissive texture or white * emissiveStrength. BaseColor is not substituted."}
        if spec["source_id"] == "Lava" and not emissive_texture and not any(emissive_factor):
            dot = G.expr(mat, "DotProduct")
            connect(base, dot, "A")
            connect(c3(mat, [.2126, .7152, .0722]), dot, "B")
            bright = G.mul(mat, G.mul(mat, dot, dot), dot)
            emissive = G.mul(mat, base, G.mul(mat, bright, G.scalar(mat, "LavaGlow", policy["optional_lava_glow_default"])))
            derivation["optional_lava_glow"] = {"parameter": "LavaGlow", "default": policy["optional_lava_glow_default"], "mapping": "Source base RGB * linear luminance^3 * LavaGlow; explicitly optional local presentation addition, not a source emissive claim."}
        G.prop(mat, emissive, "MP_EMISSIVE_COLOR")
        specular = ext.get("KHR_materials_specular", {})
        color = specular.get("specularColorFactor", [1, 1, 1])
        require(max(color) - min(color) < .00001 and not specular.get("specularColorTexture") and not specular.get("specularTexture"), "This pinned standard UE Specular translation only supports uniform texture-free specularColorFactor")
        value = .5 * float(specular.get("specularFactor", 1)) * color[0]
        G.prop(mat, G.constant(mat, value), "MP_SPECULAR")
        if specular:
            derivation["extensions"]["KHR_materials_specular"] = {"source_color_factor": color, "source_specular_factor": specular.get("specularFactor", 1), "ue_specular": value, "mapping": "Default IOR1.5: glTF F0=.04*factor; UE dielectric F0=.08*Specular. Uniform[2,2,2] maps to1 without clamping source factors."}
        transmission = ext.get("KHR_materials_transmission")
        if transmission:
            require(not transmission.get("transmissionTexture"), "Source transmission texture needs an explicitly reviewed graph")
            amount = float(transmission.get("transmissionFactor", 0))
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
            mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_THIN_TRANSLUCENT)
            mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
            thin = G.expr(mat, "ThinTranslucentMaterialOutput")
            connect(base, thin, "TransmittanceColor")
            connect(alpha, thin, "SurfaceCoverage")
            G.prop(mat, G.constant(mat, 1 - amount), "MP_OPACITY")
            derivation["extensions"]["KHR_materials_transmission"] = {"source_transmission_factor": amount, "mapping": "ThinTranslucent transmittance=linear source BaseColor, SurfaceCoverage=source alpha, root Opacity=1-transmissionFactor.", "limit": "UE thin-surface view-angle thickness and Fresnel approximation; not bit/BRDF-identical glTF volume transport."}
        elif alpha_mode == "MASK":
            G.prop(mat, alpha, "MP_OPACITY_MASK")
        elif alpha_mode == "BLEND":
            G.prop(mat, alpha, "MP_OPACITY")
    supported = {"KHR_materials_transmission", "KHR_materials_specular", "KHR_materials_emissive_strength"}
    require(set(ext) <= supported, "Unreviewed source material extension: " + str(set(ext) - supported))
    errors = MEL.recompile_material(mat)
    require(not errors, "Material compilation failed: " + str(errors))
    EAL.set_metadata_tag(mat, "PaxUserSourceMaterial", json.dumps({"source_id": spec["source_id"], "source_pool_index": spec["index"]}, sort_keys=True))
    save(mat)
    return mat, derivation


def finish_compilation():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # UE5.8 UKismetSystemLibrary routes console-manager commands directly even
    # with a null World; this registered FinishAll delegate needs no World.
    # Do not create/load a level merely to finish editor asset compilation.
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")


def slot_alias(slot):
    imported = str(slot.get_editor_property("imported_material_slot_name"))
    return imported if imported and imported != "None" else str(slot.get_editor_property("material_slot_name"))


def bind_slots(mesh, spec, material_assets):
    """Preserve section→source-alias mapping before rebuilding the full slot pool."""
    current = list(mesh.get_editor_property("static_materials"))
    aliases = spec["slot_aliases"]
    require(len(set(aliases)) == len(aliases), "Normalized material aliases are not unique")
    index_by_alias = {alias: index for index, alias in enumerate(aliases)}
    sections = []
    for lod in range(mesh.get_num_lods()):
        for section in range(mesh.get_num_sections(lod)):
            actual = MESH.get_lod_material_slot(mesh, lod, section)
            require(0 <= actual < len(current), "Native section material index is invalid")
            alias = slot_alias(current[actual])
            require(alias in index_by_alias, "Native FBX section alias absent from source material JSON: " + alias)
            sections.append((lod, section, index_by_alias[alias]))
    current_by_alias = {slot_alias(slot): slot for slot in current}
    full = []
    for index, key in enumerate(spec["slot_keys"]):
        # Existing slots keep their native imported names. A preserved unused
        # source slot needs no invented imported name and has no section to map.
        slot = current_by_alias[aliases[index]].copy() if aliases[index] in current_by_alias else unreal.StaticMaterial()
        slot.set_editor_property("material_interface", material_assets[key])
        slot.set_editor_property("material_slot_name", aliases[index])
        full.append(slot)
    mesh.set_editor_property("static_materials", full)
    for lod, section, index in sections:
        MESH.set_lod_material_slot(mesh, index, lod, section)
        require(MESH.get_lod_material_slot(mesh, lod, section) == index, "Source section→material binding did not persist")


def audit_asset(asset, kind, spec=None):
    result = {"objectPath": asset.get_path_name(), "packagePath": asset.get_path_name().split(".")[0], "kind": kind, "actualClass": asset.get_class().get_path_name()}
    if kind == "Mesh":
        require(isinstance(asset, unreal.StaticMesh) and asset.get_num_lods() == 3, "Mesh does not have three real LODs")
        triangles = [asset.get_num_triangles(i) for i in range(3)]
        source_triangles = [spec["data"]["lods"][i]["mesh"]["triangles"] for i in range(3)]
        derivation = spec.get("render_triangle_derivation", [])
        expected_triangles = [row["expectedRenderTriangles"] for row in derivation] if derivation else source_triangles
        omitted = [row["exactDuplicateCornerOmissions"] for row in derivation] if derivation else [0, 0, 0]
        require(triangles == expected_triangles and all(triangles), f"UE triangle mismatch: role={spec['role']}, actualRender={triangles}, rawSource={source_triangles}, expectedRender={expected_triangles}, exactDuplicateCornerOmissions={omitted}")
        require(triangles[0] > triangles[1] > triangles[2], "Three real decreasing LOD geometries are required")
        slots = list(asset.get_editor_property("static_materials"))
        require(len(slots) == len(spec["slot_keys"]), "Imported material slot count changed")
        require(all(MESH.get_num_uv_channels(asset, i) > 0 for i in range(3)), "LOD lost UV0")
        bounds = asset.get_bounds()
        dimensions = [2 * bounds.box_extent.x, 2 * bounds.box_extent.y, 2 * bounds.box_extent.z]
        expected = [v * 100 for v in spec["data"]["lods"][0]["mesh"]["dimensions_metres"]]
        require(all(abs(a - b) <= max(.1, abs(b) * .01) for a, b in zip(sorted(dimensions), sorted(expected))), "Imported mesh scale/dimensions differ from source metres→UEcm")
        result.update({"role": spec["role"], "lods": 3, "triangles": triangles, "sourceTriangles": source_triangles, "expectedRenderTriangles": expected_triangles, "triangleDelta": [a - b for a, b in zip(triangles, source_triangles)], "exactDuplicateCornerOmissions": omitted, "triangleDerivation": derivation, "removeDegenerates": False, "triangleRetentionLimit": "UE unconditionally skips exact duplicate-corner faces even when remove_degenerates=False; only the separately pinned27-FBX analysis and actual native confirmation authorize these exact omissions. No tolerance or arbitrary count loss is accepted.", "uv_channels": [MESH.get_num_uv_channels(asset, i) for i in range(3)], "dimensionsCentimetres": dimensions, "materialSlots": [slot.get_editor_property("material_interface").get_path_name() for slot in slots], "materialSlotAliases": [str(slot.get_editor_property("material_slot_name")) for slot in slots], "sectionMaterialIndices": [[MESH.get_lod_material_slot(asset, lod, section) for section in range(asset.get_num_sections(lod))] for lod in range(3)]})
        screens = list(MESH.get_lod_screen_sizes(asset))
        require(len(screens) == 3 and all(abs(a - b) < .0001 for a, b in zip(screens, [1., .35, .12])), "LOD screen thresholds changed")
        result["lodScreenSizes"] = screens
        build_settings = [MESH.get_lod_build_settings(asset, lod) for lod in range(3)]
        require(all(not settings.get_editor_property("remove_degenerates") for settings in build_settings), "Pinned triangle-retention build setting changed")
        result["observedLodBuildSettings"] = [{name: bool(settings.get_editor_property(name)) for name in ("remove_degenerates", "recompute_normals", "recompute_tangents", "generate_lightmap_u_vs")} for settings in build_settings]
        result["nativeNormalsEvidenceLimit"] = "Blender protected-corner proofs concern normalized source geometry. UE LOD build flags are observed separately; no bit-identical native split-normal or UV-channel-count equivalence is claimed."
        asset_root = result["packagePath"].split("/Meshes/", 1)[0]
        expected_materials = [object_path(asset_root + f"/Materials/M_User_{key[0]}_M{key[1]:02d}") for key in spec["slot_keys"]]
        require(result["materialSlots"] == expected_materials and result["materialSlotAliases"] == spec["slot_aliases"], "Actual material references/order differ from source metadata")
    elif kind == "Texture":
        require(isinstance(asset, unreal.Texture2D), "Expected Texture2D")
        dimensions = [asset.blueprint_get_size_x(), asset.blueprint_get_size_y()]
        require(dimensions == spec["dimensions"], f"Texture dimensions differ after compilation: asset={asset.get_path_name()}, actualPlatform={dimensions}, expectedSource={spec['dimensions']}")
        color = spec["variant"] in ("SRGB", "UI")
        require(asset.get_editor_property("srgb") == color, "Texture color semantics changed")
        if spec["variant"] == "Normal":
            require(asset.get_editor_property("flip_green_channel") and asset.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_NORMALMAP, "Normal handedness/compression changed")
        if spec["variant"] == "UI":
            require(asset.get_editor_property("never_stream") and asset.get_editor_property("mip_gen_settings") == unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS and asset.get_editor_property("lod_group") == unreal.TextureGroup.TEXTUREGROUP_UI and asset.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_EDITOR_ICON, "UI logo texture settings changed")
        result.update({"dimensions": dimensions, "nativeWidth": dimensions[0], "nativeHeight": dimensions[1], "variant": spec["variant"], "srgb": color})
    elif kind == "Material":
        require(isinstance(asset, unreal.Material), "Audit requires direct UMaterial, not a MaterialInstance")
        require(asset.get_editor_property("used_with_instanced_static_meshes"), "Material lacks serialized ISM usage")
        if spec["source_id"] == "Sun":
            names = {str(e.get_editor_property("parameter_name")) for e in MEL.get_material_expressions(asset) if e.get_class().get_name() in ("MaterialExpressionScalarParameter", "MaterialExpressionVectorParameter")}
            require({"StarTint", "Brightness", "SimTime"}.issubset(names), "Sun runtime parameter binding missing")
            result["runtimeParameters"] = sorted(names)
        result.update({"source_id": spec["source_id"], "sourceMaterialIndex": spec["index"]})
    else:
        require(isinstance(asset, unreal.SoundWave), "Expected USoundWave")
        duration = float(asset.get_editor_property("duration"))
        require(math.isfinite(duration) and duration > 0 and abs(duration - spec["duration"]) < .002, "Wave duration invalid/differs from its PCM source")
        result["durationSeconds"] = duration
    return result


def stage(plan, inputs):
    root = plan["stage_root"]
    require(not EAL.does_directory_exist(root) and not game_disk(root).exists(), "Staging root must be new")
    finish_compilation()  # Verify usable editor context before creating any asset.
    assets, texture_assets, material_assets, material_derivations = [], {}, {}, []
    for key, spec in sorted(inputs["textures"].items()):
        asset = import_one(spec["file"], root + "/" + spec["relative"], "Texture")
        asset.set_editor_property("srgb", spec["variant"] in ("SRGB", "UI"))
        compression = {"SRGB": unreal.TextureCompressionSettings.TC_DEFAULT, "Linear": unreal.TextureCompressionSettings.TC_MASKS, "Normal": unreal.TextureCompressionSettings.TC_NORMALMAP, "UI": unreal.TextureCompressionSettings.TC_EDITOR_ICON}[spec["variant"]]
        asset.set_editor_property("compression_settings", compression)
        if spec["variant"] == "Normal":
            asset.set_editor_property("flip_green_channel", True)
        if spec["variant"] == "UI":
            asset.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
            asset.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            asset.set_editor_property("never_stream", True)
            asset.set_editor_property("max_texture_size", 4096)
        wrap = {10497: unreal.TextureAddress.TA_WRAP, 33071: unreal.TextureAddress.TA_CLAMP, 33648: unreal.TextureAddress.TA_MIRROR}
        asset.set_editor_property("address_x", wrap[spec["sampler"].get("wrapS", 10497)])
        asset.set_editor_property("address_y", wrap[spec["sampler"].get("wrapT", 10497)])
        EAL.set_metadata_tag(asset, "PaxSourceSHA256", spec["sha256"])
        save(asset)
        texture_assets[key] = asset
        assets.append((asset, "Texture", spec))
    for key, spec in sorted(inputs["materials"].items()):
        asset, derivation = make_material(spec, root, texture_assets, plan["material_policy"])
        material_assets[key] = asset
        assets.append((asset, "Material", spec))
        material_derivations.append({"stageObjectPath": asset.get_path_name(), "canonicalObjectPath": object_path(plan["canonical_root"] + "/" + spec["relative"]), "derivation": derivation})
    for spec in inputs["meshes"]:
        asset = import_one(spec["data"]["lods"][0]["fbx"], root + "/" + spec["relative"], "Mesh")
        build = MESH.get_lod_build_settings(asset, 0)
        build.set_editor_property("remove_degenerates", False)
        MESH.set_lod_build_settings(asset, 0, build)
        finish_compilation()
        bind_slots(asset, spec, material_assets)
        for level in (1, 2):
            require(MESH.import_lod(asset, level, spec["data"]["lods"][level]["fbx"]) == level, "FBX LOD import failed")
            build = MESH.get_lod_build_settings(asset, level)
            build.set_editor_property("remove_degenerates", False)
            MESH.set_lod_build_settings(asset, level, build)
            finish_compilation()
            bind_slots(asset, spec, material_assets)
        require(MESH.set_lod_screen_sizes(asset, [1., .35, .12]), "Could not set LOD screen sizes")
        save(asset)
        assets.append((asset, "Mesh", spec))
    for spec in inputs["sounds"]:
        asset = import_one(spec["file"], root + "/" + spec["relative"], "SoundWave")
        EAL.set_metadata_tag(asset, "PaxSourceSHA256", spec["sha256"])
        save(asset)
        assets.append((asset, "SoundWave", spec))
    finish_compilation()
    for asset, _, _ in assets:
        save(asset)
    roster = []
    for asset, kind, spec in assets:
        record = audit_asset(asset, kind, spec)
        record["relative"] = spec["relative"]
        record["canonicalObjectPath"] = object_path(plan["canonical_root"] + "/" + spec["relative"])
        roster.append(record)
    require({str(path) for path in EAL.list_assets(root, recursive=True, include_folder=False)} == {r["objectPath"] for r in roster}, "Staging contains unexpected assets")
    return roster, material_derivations


def dependency_options():
    return unreal.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=True, include_game_package_references=True, include_editor_only_package_references=True)


def validate_saved_stage(plan, inputs):
    """Read all original failed-stage assets; no setters/imports/saves are used."""
    require(inputs.get("stage_recovery"), "validate-stage requires pinned original-stage/FBX/native inspection evidence")
    origin = inputs["stage_recovery"]["failure"]
    root = plan["stage_root"]
    require(tree_hashes(game_disk(root)) == origin["partial_stage_files_retained"], "Original stage file roster changed before validation")
    require(tree_hashes(PROJECT / "Content/Pax") == origin["protected_prior_content_before"], "Original protected content changed before validation")
    groups = [(inputs["meshes"], "Mesh"), (list(inputs["materials"].values()), "Material"), (list(inputs["textures"].values()), "Texture"), (inputs["sounds"], "SoundWave")]
    specifications = [(kind, spec) for group, kind in groups for spec in group]
    expected = {object_path(root + "/" + spec["relative"]) for kind, spec in specifications}
    require(len(specifications) == len(expected) == 270, "Recovery requires the exact reviewed270 assets")
    REGISTRY.scan_paths_synchronous([root], force_rescan=True)
    REGISTRY.wait_for_completion()
    require({str(path) for path in EAL.list_assets(root, recursive=True, include_folder=False)} == expected, "Saved stage has extra/missing registry objects")
    loaded = [(EAL.load_asset(object_path(root + "/" + spec["relative"])), kind, spec) for kind, spec in specifications]
    require(all(asset is not None for asset, _, _ in loaded), "Saved stage asset missing")
    finish_compilation()  # Finish load-triggered work only; never call an asset build/save.
    roster = []
    for asset, kind, spec in loaded:
        record = audit_asset(asset, kind, spec)
        record.update({"relative": spec["relative"], "canonicalObjectPath": object_path(plan["canonical_root"] + "/" + spec["relative"])})
        roster.append(record)
    require({record["objectPath"] for record in roster} == expected, "Recovery audit object roster changed")
    require(tree_hashes(game_disk(root)) == origin["partial_stage_files_retained"], "Read-only validation changed saved stage bytes")
    require(tree_hashes(PROJECT / "Content/Pax") == origin["protected_prior_content_before"], "Read-only validation changed protected prior bytes")
    return roster


def admit(plan, inputs, stage_receipt):
    root, canonical = plan["stage_root"], plan["canonical_root"]
    require(stage_receipt["stage_valid"] and stage_receipt["script_sha256"] == sha(SCRIPT), "Admission requires this exact successful stage script")
    require(stage_receipt["material_helper_sha256"] == sha(SCRIPT.parents[1] / "Materials/build_materials.py"), "Stage helper identity changed")
    require(unchanged(stage_receipt["stage_file_sha256"]), "Saved staging file bytes changed since validation")
    require(tree_hashes(game_disk(root)) == stage_receipt["stage_file_sha256"], "Staging file roster changed")
    require(tree_hashes(PROJECT / "Content/Pax") == stage_receipt["protected_prior_content_before"], "Protected content changed since staging")
    records = stage_receipt["stageRoster"]
    REGISTRY.scan_paths_synchronous([root, canonical], force_rescan=True)
    REGISTRY.wait_for_completion()
    for record in records:
        target = record["canonicalObjectPath"].split(".")[0]
        require(not EAL.does_asset_exist(target) and not game_disk(target).with_suffix(".uasset").exists(), "Refusing existing canonical target: " + target)
        referencers = REGISTRY.get_referencers(record["packagePath"], dependency_options())
        require(all(str(p).startswith(root + "/") for p in referencers), "A prior/outside package references staging; admission would modify protected work")
    rename = []
    for record in records:
        asset = EAL.load_asset(record["objectPath"])
        require(asset is not None, "Staging asset disappeared")
        target = record["canonicalObjectPath"].split(".")[0]
        rename.append(unreal.AssetRenameData(asset, target.rsplit("/", 1)[0], target.rsplit("/", 1)[-1]))
    require(TOOLS.rename_assets(rename), "Batch admission rename failed; inspect retained partial state")
    new_assets = [EAL.load_asset(record["canonicalObjectPath"]) for record in records]
    require(all(new_assets), "Canonical object missing after rename")
    for asset in new_assets:
        save(asset)
    finish_compilation()
    packages = [asset.get_outermost() for asset in new_assets]
    require(len(packages) == len(set(p.get_name() for p in packages)), "Unexpected duplicate package during reload")
    # This reflected API returns (outAnyReloaded, outErrorMessage), not a bool.
    del rename
    del new_assets
    del asset
    reloaded, error = unreal.EditorLoadingAndSavingUtils.reload_packages(packages, unreal.ReloadPackagesInteractionMode.ASSUME_POSITIVE)
    require(reloaded and not str(error), "Canonical package reload failed: " + str(error))
    REGISTRY.scan_paths_synchronous([canonical, root], force_rescan=True)
    REGISTRY.wait_for_completion()
    # Package reload can start new texture/platform-data compilation. GetSizeX/Y
    # may return nonzero placeholder dimensions until that work completes.
    reloaded_assets = [EAL.load_asset(record["canonicalObjectPath"]) for record in records]
    require(all(reloaded_assets), "Reloaded canonical asset disappeared")
    finish_compilation()
    specs = {spec["relative"]: (kind, spec) for group, kind in [(inputs["meshes"], "Mesh"), (list(inputs["materials"].values()), "Material"), (list(inputs["textures"].values()), "Texture"), (inputs["sounds"], "SoundWave")] for spec in group}
    result = []
    for record in records:
        path = record["canonicalObjectPath"]
        asset = EAL.load_asset(path)
        kind, spec = specs[record["relative"]]
        fresh = audit_asset(asset, kind, spec)
        if kind == "Mesh":
            require(fresh["sectionMaterialIndices"] == record["sectionMaterialIndices"], "Section material mapping changed across canonical rename/reload")
        dependencies = [str(p) for p in REGISTRY.get_dependencies(fresh["packagePath"], dependency_options())]
        require(not any(p == root or p.startswith(root + "/") for p in dependencies), "Canonical package still depends on staging: " + path)
        fresh["dependencies"] = dependencies
        result.append(fresh)
    require(unchanged(stage_receipt["protected_prior_content_before"]), "Protected prior content was modified during admission")
    allowed_new_packages = {str(game_disk(r["packagePath"]).resolve()) for r in result}
    current = tree_hashes(PROJECT / "Content/Pax")
    unexpected = [path for path in current if path not in stage_receipt["protected_prior_content_before"] and str(Path(path).with_suffix("")) not in allowed_new_packages]
    require(not unexpected, "Admission created unrostered canonical files: " + str(unexpected))
    require({str(p) for p in EAL.list_assets(canonical, recursive=True, include_folder=False)} == {r["objectPath"] for r in result}, "Canonical root has extra/missing assets")
    return result, tree_hashes(game_disk(canonical)), {str(p) for p in EAL.list_assets(root, recursive=True, include_folder=False)}


def audit_admitted(plan, inputs):
    """Complete only the audit of already saved canonical bytes; never rename/save."""
    require(inputs.get("canonical_recovery"), "audit-admitted requires pinned successful-stage/failure/canonical snapshots")
    origin = inputs["canonical_recovery"]
    snapshot = origin["snapshot"]
    root, canonical = plan["stage_root"], plan["canonical_root"]
    specifications = {spec["relative"]: (kind, spec) for group, kind in [(inputs["meshes"], "Mesh"), (list(inputs["materials"].values()), "Material"), (list(inputs["textures"].values()), "Texture"), (inputs["sounds"], "SoundWave")] for spec in group}
    records = origin["successful_stage"]["stageRoster"]
    require(len(records) == len(specifications) == 270, "Canonical completion requires all270 assets")
    expected = {record["canonicalObjectPath"] for record in records}
    require(expected == {row["objectPath"] for row in plan["expectedCanonicalRoster"]}, "Canonical completion naming roster differs")
    REGISTRY.scan_paths_synchronous([canonical, root], force_rescan=True)
    REGISTRY.wait_for_completion()
    require({str(path) for path in EAL.list_assets(canonical, recursive=True, include_folder=False)} == expected, "Canonical registry has extra/missing assets")
    loaded = [(EAL.load_asset(record["canonicalObjectPath"]), record) for record in records]
    require(all(asset is not None for asset, _ in loaded), "Saved canonical asset disappeared")
    finish_compilation()  # AFTER loading every saved package, before texture size assertions.
    result = []
    for asset, record in loaded:
        kind, spec = specifications[record["relative"]]
        require(kind == record["kind"] and asset.get_path_name() == record["canonicalObjectPath"], "Canonical class/path provenance changed")
        fresh = audit_asset(asset, kind, spec)
        if kind == "Mesh":
            require(fresh["sectionMaterialIndices"] == record["sectionMaterialIndices"], "Canonical mesh section mapping differs from successful stage")
        dependencies = [str(path) for path in REGISTRY.get_dependencies(fresh["packagePath"], dependency_options())]
        require(not any(path == root or path.startswith(root + "/") for path in dependencies), "Saved canonical asset depends on staging: " + fresh["objectPath"])
        fresh["dependencies"] = dependencies
        result.append(fresh)
    require({row["objectPath"] for row in result} == expected, "Canonical audit did not cover the closed270-asset roster")
    require(tree_hashes(PROJECT / "Content/Pax") == snapshot["all_pax_after_failure"] and tree_hashes(game_disk(canonical)) == snapshot["canonical_file_sha256"], "Read-only completion changed canonical or prior asset bytes")
    require(tree_hashes(game_disk(root)) == snapshot["stage_disk_files"], "Read-only completion changed stage disk state")
    return result, tree_hashes(game_disk(canonical)), sorted(str(path) for path in EAL.list_assets(root, recursive=True, include_folder=False))


def main():
    global G, MESH
    MESH = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    require(MESH is not None, "StaticMeshEditorSubsystem is unavailable. Launch full editor startup with -ExecutePythonScript=... -RenderOffscreen; do not use -run=pythonscript. No assets have been written by this run.")
    plan_path = Path(os.environ.get("PAX_USER_SPACE_PLAN", str(AUDIT / "unreal-import-plan.json")))
    plan_hash = sha(plan_path)
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    mode = os.environ.get("PAX_USER_SPACE_MODE", "stage")
    require(mode in ("stage", "validate-stage", "admit", "audit-admitted"), "Mode must be stage, validate-stage, admit or audit-admitted")
    require(bool(plan.get("canonical_recovery")) == (mode == "audit-admitted"), "Canonical recovery plan may ONLY use audit-admitted; no import/rename/save mode is permitted")
    output = Path(plan["admission_receipt"] if mode in ("admit", "audit-admitted") else plan["stage_receipt"])
    require(not output.exists(), "Output receipt must be new")
    require(plan["stage_root"].startswith("/Game/PaxImportStaging/") and plan["canonical_root"] == "/Game/Pax/UserAssets/20261117", "Unexpected staging/canonical roots")
    protected = tree_hashes(PROJECT / "Content/Pax")
    inputs = preflight(plan)  # All input receipts, bytes, units and audio checked before UE writes.
    expected = {object_path(plan["canonical_root"] + "/" + spec["relative"]): kind for group, kind in [(inputs["meshes"], "Mesh"), (list(inputs["materials"].values()), "Material"), (list(inputs["textures"].values()), "Texture"), (inputs["sounds"], "SoundWave")] for spec in group}
    require(expected == {entry["objectPath"]: entry["kind"] for entry in plan["expectedCanonicalRoster"]}, "Derived asset roster differs from reviewed270-asset plan")
    configured_cook_scope = cook_scope(plan)
    require(configured_cook_scope["canonical_covered"], "Canonical directory lacks required always-cook scope for code-loaded audio/UI textures")
    G = graph_helpers()  # Only reviewed expression helpers; never make_material()/old masters.
    receipt = {"schema": "pax-user-space-ue-import-v1", "mode": mode, "plan_sha256": plan_hash, "script_sha256": sha(SCRIPT), "material_helper_sha256": sha(SCRIPT.parents[1] / "Materials/build_materials.py"), "source_manifest_sha256": plan["source_manifest_sha256"], "normalization_receipt_sha256": inputs["normalization_hash"], "audio_receipt_sha256": plan["audio_receipt_sha256"], "branding_source_sha256": plan["branding"]["source_sha256"], "branding_receipt_sha256": plan["branding"]["receipt_sha256"], "source_original_count": 11, "configured_cook_scope": configured_cook_scope, "protected_prior_content_before": protected, "canonical_admission_completed": False, "not_a_game_dev_cli_seal": True}
    RUN_CONTEXT.update({"receipt": receipt, "inputs": inputs, "plan": plan})
    if mode == "audit-admitted":
        receipt["protected_prior_content_before"] = inputs["canonical_recovery"]["snapshot"]["protected_prior_content"]
    if mode == "stage":
        roster, derivations = stage(plan, inputs)
        require(tree_hashes(PROJECT / "Content/Pax") == protected, "Staging changed prior Content/Pax bytes")
        receipt.update({"stage_valid": True, "stageRoster": roster, "material_derivations": derivations, "stage_file_sha256": tree_hashes(game_disk(plan["stage_root"])), "protected_prior_content_after": tree_hashes(PROJECT / "Content/Pax")})
    elif mode == "validate-stage":
        roster = validate_saved_stage(plan, inputs)
        receipt.update({"stage_valid": True, "stageRoster": roster, "stage_file_sha256": tree_hashes(game_disk(plan["stage_root"])), "protected_prior_content_after": tree_hashes(PROJECT / "Content/Pax"), "asset_writes_during_validation": False, "material_graph_provenance": inputs["stage_recovery"]["material_graph_provenance"], "recovery_policy": plan["stage_recovery"]})
    elif mode == "audit-admitted":
        roster, hashes, stage_paths = audit_admitted(plan, inputs)
        current = tree_hashes(PROJECT / "Content/Pax")
        receipt.update({"canonical_admission_completed": True, "canonicalRoster": roster, "canonical_file_sha256": hashes, "protected_prior_content_after": {path: current[path] for path in receipt["protected_prior_content_before"]}, "asset_writes_during_completion_audit": False, "canonical_completion_policy": plan["canonical_recovery"], "canonical_completion_basis": "The pinned prior admission already renamed/saved/reloaded the files but failed its first texture audit. This fresh process loaded and fully audited all270 unchanged saved canonical assets after finishing load-triggered compilation. No new rename/import/save occurred in this completion run.", "stage_registry_paths_observed": stage_paths, "stage_disk_file_sha256_observed": tree_hashes(game_disk(plan["stage_root"]))})
    else:
        previous = load_json_pinned(plan["stage_receipt"], os.environ.get("PAX_USER_STAGE_RECEIPT_SHA256"))
        require(previous["plan_sha256"] == plan_hash and previous["normalization_receipt_sha256"] == inputs["normalization_hash"] and previous["audio_receipt_sha256"] == plan["audio_receipt_sha256"], "Stage/admission input identity changed")
        roster, hashes, redirects = admit(plan, inputs, previous)
        current = tree_hashes(PROJECT / "Content/Pax")
        receipt.update({"canonical_admission_completed": True, "canonicalRoster": roster, "canonical_file_sha256": hashes, "protected_prior_content_after": {path: current[path] for path in protected}, "stage_redirector_paths_retained": sorted(redirects), "redirector_policy": "Only new staging redirectors retained as evidence. No unsupported Python FixupReferencers call and no deletion/resave of prior assets."})
    require(sha(plan_path) == plan_hash and unchanged(inputs["original_hashes"]) and unchanged(inputs["normalized_hashes"]) and unchanged(inputs["audio_hashes"]) and unchanged(inputs["branding_hashes"]), "Plan/original/normalized/audio/branding input changed during import")
    require(not inputs.get("stage_recovery") or unchanged(inputs["stage_recovery"]["hashes"]), "Pinned failed-stage/analysis/native-inspection inputs changed")
    require(not inputs.get("canonical_recovery") or unchanged(inputs["canonical_recovery"]["hashes"]), "Pinned canonical snapshot/origin receipts changed")
    receipt["all_input_hashes_unchanged"] = True
    receipt["success"] = True
    receipt["completed_utc"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
    receipt["validation_scope"] = "Saved/reloaded editor assets, native LOD/material/texture/wave properties and protected/source bytes. Not cooked runtime, GPU frame, audible playback or performance acceptance. Root must extend and run its typed runtime audit from canonicalRoster after actual admission."
    write_new(output, receipt)
    unreal.log("[PaxUserImport] " + json.dumps({"mode": mode, "success": True, "assets": len(roster), "receipt": str(output), "receipt_sha256": sha(output)}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        if RUN_CONTEXT:
            failure = dict(RUN_CONTEXT["receipt"])
            failure.update({"success": False, "stage_valid": False, "error": str(error)[:8192], "protected_prior_content_unchanged": unchanged(failure["protected_prior_content_before"]), "protected_prior_content_after_failure": tree_hashes(PROJECT / "Content/Pax"), "partial_stage_files_retained": tree_hashes(game_disk(RUN_CONTEXT["plan"]["stage_root"]))})
            stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S_%f")
            write_new(AUDIT / ("unreal-import-failure-" + stamp + ".json"), failure)
        raise
