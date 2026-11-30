"""Stage, compile and safely migrate two receipt-owned solar masters.

Existing M_PaxStar and every other canonical package remain byte-identical.
Schema1 updates require successful receipts and unchanged source package hashes.
Canonical UObject identities are retained. Backups precede in-place graph writes.
Only same-schema, structurally valid owned solar assets may be reused. No
runtime textures, wall-time shader node, lights or particle assets are created.
"""
from pathlib import Path
import datetime
import hashlib
import json
import shutil
import sys
import uuid

PROJECT = Path(__file__).resolve().parents[3]
TAG = "PaxSolarMaterialSchema"
LEGACY_SPEC = {"version": 1, "surface": "normal3d-two-value-noises-one-octave-limb-darkened",
        "halo": "uv-annulus-value1-two-sided-additive", "time": "SimTime-seconds",
        "brightness": {"surface": 3.0, "halo": 0.45}, "spectrum": 0.5,
        "radiance_limit": 4.0, "surface_noise_levels": [1, 1], "texture_dependency": False}
LEGACY_SCHEMA = "1:" + hashlib.sha256(json.dumps(LEGACY_SPEC, sort_keys=True).encode()).hexdigest()
SPEC = dict(LEGACY_SPEC, version=2, brightness={"surface":24.0,"halo":3.5}, radiance_limit=64.0,
            surface_normal_scale=24.0, convection_floor=.42, fine_floor=.85, limb_darkening=.50,
            colors={"WarmColor":[1.0,.56,.16],"AmberColor":[1.0,.84,.43],"CoolColor":[.65,.82,1.0]},
            exposure_reference_ev100=3.0, decal_response="None", apply_translucency_fogging=False,
            graph_texture_dependencies=0, compiled_pipeline_sampler_budget={"surface":0,"halo":1})
SCHEMA = "2:" + hashlib.sha256(json.dumps(SPEC, sort_keys=True).encode()).hexdigest()
NAMES = ("M_PaxSolarSurface", "M_PaxSolarHalo")
PATHS = {name: "/Game/Pax/Materials/" + name for name in NAMES}


def find_owned_receipt(name, schema, source_sha256, receipts_dir):
    for path in sorted(Path(receipts_dir).glob("solar_*.json"), reverse=True):
        raw = path.read_bytes()
        try:
            record = json.loads(raw)
        except (ValueError, UnicodeDecodeError):
            continue
        if (record.get("success") is True and record.get("legacy_preserved") is True and
            record.get("schema") == schema and record.get("canonical_paths") == PATHS and
            record.get("canonical_sha256",{}).get(name) == source_sha256):
            return {"path":str(path),"sha256":hashlib.sha256(raw).hexdigest(),"schema":schema}
    raise RuntimeError("No successful owned solar receipt matches source hash: " + name)


def write_recovery_receipt(run_id, schema, restored, receipts_dir, protected_preserved):
    if not protected_preserved:
        raise RuntimeError("Cannot seal recovery while protected canonical hashes differ")
    if schema not in (LEGACY_SCHEMA,SCHEMA) or not restored or Path(run_id).name != run_id or not run_id.startswith("solar_"):
        raise RuntimeError("Invalid solar recovery identity")
    sources = {}
    for name, entry in restored.items():
        if name not in PATHS or any(len(entry.get(key,"")) != 64 or any(c not in "0123456789abcdef" for c in entry[key])
                                   for key in ("source_sha256","restored_sha256")):
            raise RuntimeError("Invalid recovery material/hash")
        sources[name] = find_owned_receipt(name,schema,entry["source_sha256"],receipts_dir)
    record = {"run_id":run_id,"operation":"rollback_recovery","success":True,"migration_success":False,
              "schema":schema,"recipe":LEGACY_SPEC if schema == LEGACY_SCHEMA else SPEC,
              "canonical_paths":PATHS,"canonical_sha256":{name:entry["restored_sha256"] for name,entry in restored.items()},
              "legacy_preserved":True,"restored_from":sources,
              "meaning":"Only restoration of the prior validated recipe succeeded. The attempted schema2 migration failed."}
    target = Path(receipts_dir)/(run_id+"_rollback_success.json")
    if target.exists():
        raise RuntimeError("Solar recovery receipt already exists")
    pending = target.with_suffix(".pending")
    pending.write_text(json.dumps(record,indent=2),encoding="utf8")
    pending.replace(target)
    return str(target)


def validate_shader_statistics(errors, values, spec=SPEC, halo=False, material_texture_count=0):
    # UMaterial defaults MDR_ColorNormalRoughness (Material.cpp1217). UE5.8's
    # HLSLMaterialTranslator1771-1786 adds three DBuffer sample estimates for it,
    # including unlit materials. ValueALU itself adds none (11973-11978).
    # Only faithful schema1 recovery retains that original response; schema2
    # disables it and still requires exactly zero material-node texture samples.
    expected_pixel_samples = 3 if spec is LEGACY_SPEC else 0
    # GetSamplerUsage is a MAX over all compiled material/mesh/pipeline shaders
    # (MaterialShader.cpp3888, RenderCore/ShaderMap.cpp877), not graph dependencies.
    # Native UE5.8 Windows v4/v5 measured opaque0/additive1, even after fogging
    # removal reduced Halo PS198->155 / VS297->140. Keep this exact observed
    # pipeline budget; the particular remaining permutation/resource is not
    # exposed by MaterialEditingLibrary and is not claimed here.
    expected_samplers = 1 if halo else 0
    if (errors or material_texture_count != 0 or values["num_pixel_shader_instructions"] <= 0 or values["num_samplers"] != expected_samplers or
        values["num_vertex_texture_samples"] != 0 or values["num_pixel_texture_samples"] != expected_pixel_samples):
        raise RuntimeError("Solar shader statistics failed: " + str(errors or values))


def execute_transaction(records, backend):
    """All ownership and stage checks precede canonical writes; undo own writes."""
    reused = [record for record in records if backend.inspect_existing(record)]
    for record in reused:
        backend.validate_canonical(record)
    staged = [(record, backend.stage(record)) for record in records if record not in reused]
    for record, path in staged:
        backend.validate(record, path)
    snapshots = {record:backend.snapshot(record) for record, _ in staged}
    touched = []
    try:
        for record, path in staged:
            touched.append(record)  # Also roll back a partially failed duplicate/save.
            backend.promote(record, path)
        for record, _ in staged:
            backend.validate_canonical(record)
    except Exception as original:
        failures = []
        for record in reversed(touched):
            try:
                backend.rollback_new(record)
            except Exception as error:
                failures.append(str(error))
        if failures:
            raise RuntimeError("Solar promotion failed; rollback requires recovery: " + "; ".join(failures)) from original
        raise
    return {"created": [record for record, _ in staged if snapshots[record] is None],
            "updated": [record for record, _ in staged if snapshots[record] is not None], "reused": reused}


def graph_builders(unreal, graph, spec=SPEC):
    """Return actual graph builders; arithmetic stays scalar or float3 explicitly."""
    def subtract(mat, a, b):
        return graph.binary(mat, "Subtract", a, b)
    def bounded(mat, value, maximum):
        return graph.mul(mat, graph.unary(mat, "Saturate", graph.mul(mat, value,
                         graph.constant(mat, 1.0 / maximum))), graph.constant(mat, maximum))
    def noise(mat, position, levels):
        # Resolve the installed reflected enum by semantic spelling, not a guessed
        # Python capitalization of native NOISEFUNCTION_ValueALU.
        enum = next((getattr(unreal.NoiseFunction, name) for name in dir(unreal.NoiseFunction)
                     if name.replace("_", "").lower().endswith("valuealu")), None)
        if enum is None:
            raise RuntimeError("Installed UE lacks computational ValueALU noise enum")
        node = graph.expr(mat, "Noise", scale=1.0, quality=1, levels=levels,
                          noise_function=enum, turbulence=False, output_min=0.0, output_max=1.0)
        graph.link(mat, position, node, "World Position")
        return node
    def palette(mat, spectrum):
        colors = spec.get("colors",{"WarmColor":(1.0,.25,.035),"AmberColor":(1.0,.65,.24),"CoolColor":(.38,.65,1.0)})
        warm = graph.vector(mat, "WarmColor", tuple(colors["WarmColor"]))
        amber = graph.vector(mat, "AmberColor", tuple(colors["AmberColor"]))
        cool = graph.vector(mat, "CoolColor", tuple(colors["CoolColor"]))
        middle = graph.lerp(mat, warm, amber, spectrum)
        blue = graph.unary(mat, "Saturate", graph.mul(mat,
            subtract(mat, spectrum, graph.constant(mat, .68)), graph.constant(mat, 3.125)))
        return graph.lerp(mat, middle, cool, blue)
    def setup(mat, halo):
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        mat.set_editor_property("material_decal_response",unreal.MaterialDecalResponse.MDR_COLOR_NORMAL_ROUGHNESS
                                if spec is LEGACY_SPEC else unreal.MaterialDecalResponse.MDR_NONE)
        mat.set_editor_property("use_translucency_vertex_fog",spec is LEGACY_SPEC)
        if halo:
            mat.set_editor_property("two_sided", True)
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
        return (graph.scalar(mat, "SimTime", 0.0),
                graph.scalar(mat, "Spectrum", .5),
                bounded(mat, graph.scalar(mat, "Brightness", spec["brightness"]["halo" if halo else "surface"]),
                        spec["radiance_limit"]))
    def surface(mat):
        time, spectrum, brightness = setup(mat, False)
        random = subtract(mat, graph.expr(mat, "PerInstanceRandom"), graph.constant(mat, .5))
        spectrum = graph.unary(mat, "Saturate", graph.add(mat, spectrum,
            graph.mul(mat, random, graph.constant(mat, .60))))
        drift = graph.mul(mat, graph.mul(mat, time, graph.constant(mat, .012)),
                          graph.vector(mat, "FlowDirection", (.23, .11, .07)))
        position = graph.add(mat, graph.mul(mat, graph.expr(mat, "VertexNormalWS"),
                             graph.constant(mat, spec.get("surface_normal_scale",8.0))), drift)
        cell = graph.unary(mat, "Saturate", graph.mul(mat,
            subtract(mat, noise(mat, position, 1), graph.constant(mat, .22)), graph.constant(mat, 1.7)))
        cell = graph.mul(mat, cell, cell)
        fine = noise(mat, graph.mul(mat, position, graph.constant(mat, 3.1)), 1)
        floor, fine_floor = spec.get("convection_floor",.10), spec.get("fine_floor",.70)
        convection = graph.mul(mat, graph.add(mat, graph.constant(mat, floor),
            graph.mul(mat, cell, graph.constant(mat, 1.0-floor))),
            graph.add(mat, graph.constant(mat, fine_floor), graph.mul(mat, fine, graph.constant(mat, 1.0-fine_floor))))
        fresnel = graph.expr(mat, "Fresnel", exponent=2.0, base_reflect_fraction=0.0)
        limb = subtract(mat, graph.constant(mat, 1.0), graph.mul(mat, fresnel, graph.constant(mat, spec.get("limb_darkening",.65))))
        emission = graph.mul(mat, palette(mat, spectrum), graph.mul(mat, brightness,
                           graph.mul(mat, convection, limb)))
        graph.prop(mat, emission, "MP_EMISSIVE_COLOR")
    def halo(mat):
        time, spectrum, brightness = setup(mat, True)
        spectrum = graph.unary(mat, "Saturate", spectrum)
        uv = subtract(mat, graph.expr(mat, "TextureCoordinate"),
                      graph.expr(mat, "Constant2Vector", r=.5, g=.5))
        radius = graph.mul(mat, graph.unary(mat, "Length", uv), graph.constant(mat, 2.0))
        inner = graph.unary(mat, "Saturate", graph.mul(mat,
            subtract(mat, radius, graph.constant(mat, .40)), graph.constant(mat, 5.0)))
        outer = graph.unary(mat, "Saturate", graph.mul(mat,
            subtract(mat, graph.constant(mat, 1.0), radius), graph.constant(mat, 4.0)))
        shape = graph.mul(mat, graph.mul(mat, inner, inner), graph.mul(mat, outer, outer))
        position = graph.binary(mat, "AppendVector", graph.mul(mat, uv, graph.constant(mat, 7.0)),
                                graph.mul(mat, time, graph.constant(mat, .02)))
        flutter = graph.add(mat, graph.constant(mat, .20),
                            graph.mul(mat, noise(mat, position, 1), graph.constant(mat, .80)))
        graph.prop(mat, graph.mul(mat, palette(mat, spectrum), brightness), "MP_EMISSIVE_COLOR")
        graph.prop(mat, graph.mul(mat, shape, flutter), "MP_OPACITY")
    return {NAMES[0]: surface, NAMES[1]: halo}


def make_backend(unreal, run_id):
    import build_materials as graph
    library, tools, mel = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialEditingLibrary
    builders = graph_builders(unreal, graph)
    legacy_builders = graph_builders(unreal, graph, LEGACY_SPEC)
    class Backend:
        def __init__(self):
            self.root = "/Game/PaxSolarStaging/" + run_id
            self.created = {}
            self.existing = {}
            self.backups = {}
            self.rollback_results = {}
            self.compile_results = {}
            self.shader_statistics = {}
            self.protected_hashes = package_hashes()
        def save(self, asset):
            if not library.save_loaded_asset(asset, only_if_is_dirty=False):
                raise RuntimeError("Solar save failed: " + asset.get_path_name())
        def inspect_existing(self, name):
            if not library.does_asset_exist(PATHS[name]):
                return False
            asset = library.load_asset(PATHS[name])
            schema = str(library.get_metadata_tag(asset, TAG))
            if not isinstance(asset, unreal.Material) or schema not in (SCHEMA,LEGACY_SCHEMA):
                raise RuntimeError("Refusing unowned/different solar destination: " + PATHS[name])
            source = PROJECT / "Content" / (PATHS[name].removeprefix("/Game/") + ".uasset")
            if any(source.with_suffix(suffix).exists() for suffix in (".uexp",".ubulk")):
                raise RuntimeError("Solar source sidecar has no prior receipt hash: " + str(source))
            digest = hashlib.sha256(source.read_bytes()).hexdigest()
            proof = find_owned_receipt(name,schema,digest,PROJECT/"Saved/PaxImport")
            self.existing[name] = {"asset":asset,"schema":schema,"source_sha256":digest,"receipt":proof}
            self.validate(name,PATHS[name],LEGACY_SPEC if schema == LEGACY_SCHEMA else SPEC)
            return schema == SCHEMA
        def compile_checked(self, asset, spec=SPEC):
            errors = [str(error) for error in mel.recompile_material(asset)]
            # Installed UE5.8 GetStatistics submits pending material shader jobs
            # and FinishCompilation before returning (MaterialEditingLibrary.cpp2123).
            statistics = mel.get_statistics(asset)
            values = {key:int(statistics.get_editor_property(key)) for key in (
                "num_pixel_shader_instructions","num_vertex_shader_instructions","num_samplers",
                "num_pixel_texture_samples","num_vertex_texture_samples")}
            used_textures = [texture.get_path_name() for texture in mel.get_material_used_textures(asset)]
            self.compile_results[asset.get_path_name()] = errors
            self.shader_statistics[asset.get_path_name()] = dict(values,
                material_decal_response=str(asset.get_editor_property("material_decal_response")),
                apply_translucency_fogging=bool(asset.get_editor_property("use_translucency_vertex_fog")),
                expected_pixel_texture_samples=3 if spec is LEGACY_SPEC else 0,
                material_texture_dependencies=used_textures,
                expected_pipeline_samplers=1 if asset.get_name() == NAMES[1] else 0,
                sampler_statistic_meaning="Maximum over all compiled material/mesh/pipeline shaders; not material texture dependencies")
            validate_shader_statistics(errors,values,spec,halo=asset.get_name() == NAMES[1],material_texture_count=len(used_textures))
        def stage(self, name):
            library.make_directory(self.root)
            asset = tools.create_asset(name, self.root, unreal.Material, unreal.MaterialFactoryNew())
            if asset is None:
                raise RuntimeError("Solar stage creation failed: " + name)
            builders[name](asset)
            library.set_metadata_tag(asset, TAG, SCHEMA)
            self.compile_checked(asset)
            self.save(asset)
            return asset.get_path_name()
        def validate(self, name, path, spec=SPEC):
            asset = library.load_asset(path)
            expected_schema = LEGACY_SCHEMA if spec is LEGACY_SPEC else SCHEMA
            if not isinstance(asset, unreal.Material) or str(library.get_metadata_tag(asset, TAG)) != expected_schema:
                raise RuntimeError("Solar ownership/schema mismatch: " + path)
            if asset.get_editor_property("shading_model") != unreal.MaterialShadingModel.MSM_UNLIT:
                raise RuntimeError("Solar master must be unlit")
            expected_decals = (unreal.MaterialDecalResponse.MDR_COLOR_NORMAL_ROUGHNESS
                               if spec is LEGACY_SPEC else unreal.MaterialDecalResponse.MDR_NONE)
            if asset.get_editor_property("material_decal_response") != expected_decals:
                raise RuntimeError("Solar material has unexpected implicit DBuffer reads")
            if bool(asset.get_editor_property("use_translucency_vertex_fog")) != (spec is LEGACY_SPEC):
                raise RuntimeError("Solar material has unexpected implicit translucency fog sampling")
            if list(mel.get_material_used_textures(asset)):
                raise RuntimeError("Solar graph unexpectedly depends on material texture assets")
            nodes = list(mel.get_material_expressions(asset))
            parameters = {}
            noises = []
            for node in nodes:
                kind = node.get_class().get_name()
                allowed = {"Constant","Constant2Vector","ScalarParameter","VectorParameter","VertexNormalWS",
                           "PerInstanceRandom","Add","Subtract","Multiply","Noise","Saturate","Fresnel",
                           "LinearInterpolate","TextureCoordinate","Length","AppendVector"}
                if kind.removeprefix("MaterialExpression") not in allowed:
                    raise RuntimeError("Solar graph has forbidden wall-time/texture/custom dependency: " + kind)
                if kind in ("MaterialExpressionScalarParameter", "MaterialExpressionVectorParameter"):
                    key = str(node.get_editor_property("parameter_name"))
                    if key in parameters:
                        raise RuntimeError("Duplicate solar parameter: " + key)
                    parameters[key] = node
                if kind == "MaterialExpressionNoise":
                    noises.append(node)
            if len(noises) != (2 if name == NAMES[0] else 1) or any(
                node.get_editor_property("levels") != 1 or
                not str(node.get_editor_property("noise_function")).replace("_","").lower().split(":")[0].endswith("valuealu")
                for node in noises):
                raise RuntimeError("Solar graph exceeds one-level ValueALU noise budget")
            for key, value in {"SimTime":0.0,"Spectrum":.5,"Brightness":spec["brightness"]["halo" if name == NAMES[1] else "surface"]}.items():
                if key not in parameters or abs(parameters[key].get_editor_property("default_value") - value) > 1.e-5:
                    raise RuntimeError("Solar scalar default mismatch: " + key)
            for key, rgb in spec.get("colors",{}).items():
                if key not in parameters:
                    raise RuntimeError("Solar color parameter missing: " + key)
                color = parameters[key].get_editor_property("default_value")
                if any(abs(getattr(color,channel)-value)>1.e-5 for channel,value in zip(("r","g","b"),rgb)):
                    raise RuntimeError("Solar color default mismatch: " + key)
            if mel.get_material_property_input_node(asset, unreal.MaterialProperty.MP_EMISSIVE_COLOR) is None:
                raise RuntimeError("Solar emissive output is disconnected")
            if name == NAMES[1] and (not asset.get_editor_property("two_sided") or
                asset.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_ADDITIVE or
                mel.get_material_property_input_node(asset, unreal.MaterialProperty.MP_OPACITY) is None):
                raise RuntimeError("Solar halo must have two-sided additive opacity")
        def snapshot(self, name):
            if name not in self.existing:
                return None
            source = self.existing[name]
            binary = PROJECT/"Saved/PaxImport"/(run_id+"-sources")/(name+".uasset")
            binary.parent.mkdir(parents=True,exist_ok=True)
            if binary.exists():
                raise RuntimeError("Solar source backup already exists")
            package = PROJECT/"Content"/(PATHS[name].removeprefix("/Game/")+".uasset")
            shutil.copy2(package,binary)
            if hashlib.sha256(binary.read_bytes()).hexdigest() != source["source_sha256"]:
                raise RuntimeError("Solar source changed before snapshot: " + name)
            backup_path = self.root+"/Backups/"+name
            library.make_directory(self.root+"/Backups")
            backup = library.duplicate_asset(PATHS[name],backup_path)
            if backup is None:
                raise RuntimeError("Solar backup duplicate failed: " + name)
            # Package metadata is not copied by DuplicateAsset.
            library.set_metadata_tag(backup,TAG,source["schema"])
            self.save(backup)
            self.validate(name,backup_path,LEGACY_SPEC if source["schema"] == LEGACY_SCHEMA else SPEC)
            self.backups[name] = {"path":backup_path,"source_binary":str(binary),
                "source_sha256":source["source_sha256"],"schema":source["schema"],"receipt":source["receipt"]}
            return self.backups[name]
        def rebuild(self, asset, name, builders_by_name, schema):
            # DeleteAllMaterialExpressions retains alternating nodes in installed
            # UE5.8; delete a copied expression list individually instead.
            for node in list(mel.get_material_expressions(asset)):
                mel.delete_material_expression(asset,node)
            if mel.get_num_material_expressions(asset) != 0:
                raise RuntimeError("Solar graph reset left stale nodes")
            builders_by_name[name](asset)
            library.set_metadata_tag(asset,TAG,schema)
            self.compile_checked(asset,LEGACY_SPEC if schema == LEGACY_SCHEMA else SPEC)
            self.save(asset)
        def promote(self, name, stage):
            if name in self.existing:
                source = self.existing[name]
                package = PROJECT/"Content"/(PATHS[name].removeprefix("/Game/")+".uasset")
                if hashlib.sha256(package.read_bytes()).hexdigest() != source["source_sha256"]:
                    raise RuntimeError("Solar source changed after snapshot: " + name)
                asset = library.load_asset(PATHS[name])
                if asset != source["asset"] or str(library.get_metadata_tag(asset,TAG)) != source["schema"]:
                    raise RuntimeError("Solar canonical object changed concurrently")
                self.created[name] = asset
                self.rebuild(asset,name,builders,SCHEMA)
            else:
                asset = library.duplicate_asset(stage, PATHS[name])
                if asset is None:
                    raise RuntimeError("Solar duplicate failed: " + name)
                self.created[name] = asset
                library.set_metadata_tag(asset,TAG,SCHEMA)
                self.compile_checked(asset)
                self.save(asset)
        def validate_canonical(self, name):
            self.validate(name, PATHS[name])
            if package_hashes() != self.protected_hashes:
                raise RuntimeError("Non-solar canonical package bytes changed")
        def rollback_new(self, name):
            if name not in self.created or name in self.rollback_results:
                return
            asset = library.load_asset(PATHS[name])
            if asset != self.created[name]:
                raise RuntimeError("Refusing rollback of a foreign concurrent asset: " + PATHS[name])
            if name in self.backups:
                previous = self.backups[name]
                old_builders = legacy_builders if previous["schema"] == LEGACY_SCHEMA else builders
                self.rebuild(asset,name,old_builders,previous["schema"])
                self.validate(name,PATHS[name],LEGACY_SPEC if previous["schema"] == LEGACY_SCHEMA else SPEC)
                self.rollback_results[name] = "prior recipe restored in-place; original binary backup retained"
            elif not library.delete_asset(PATHS[name]):
                raise RuntimeError("Solar rollback failed: " + PATHS[name])
            else:
                self.rollback_results[name] = "new canonical asset removed"
        def seal_recovery(self):
            grouped = {}
            for name in self.rollback_results:
                if name not in self.backups:
                    continue
                backup = self.backups[name]
                spec = LEGACY_SPEC if backup["schema"] == LEGACY_SCHEMA else SPEC
                self.validate(name,PATHS[name],spec)
                package = PROJECT/"Content"/(PATHS[name].removeprefix("/Game/")+".uasset")
                grouped.setdefault(backup["schema"],{})[name] = {
                    "source_sha256":backup["source_sha256"],
                    "restored_sha256":hashlib.sha256(package.read_bytes()).hexdigest()}
            return [write_recovery_receipt(run_id+"_schema"+schema.split(":")[0],schema,entries,
                    PROJECT/"Saved/PaxImport",package_hashes() == self.protected_hashes)
                    for schema,entries in grouped.items()]
    return Backend()


def package_hashes():
    excluded = {PROJECT / "Content" / (path.removeprefix("/Game/") + suffix)
                for path in PATHS.values() for suffix in (".uasset", ".uexp", ".ubulk")}
    return {str(path): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in (PROJECT / "Content/Pax").rglob("*")
            if path.is_file() and path.suffix in (".uasset", ".uexp", ".ubulk") and path not in excluded}


def main():
    import unreal
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    run_id = "solar_" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S") + "_" + uuid.uuid4().hex[:8]
    before = package_hashes()
    backend = make_backend(unreal, run_id)
    receipt = {"run_id": run_id, "schema": SCHEMA, "recipe": SPEC, "success": False,
               "canonical_paths": PATHS, "staging": backend.root, "legacy_sha256": before,
               "builder_sha256":hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
               "migration_source_schema":LEGACY_SCHEMA,
               "rollback_boundary":"Prior material recipe and UObject identity restored; validated recovery receives a separate provenance receipt with postrollback hashes. Original binary copies retained."}
    try:
        receipt["transaction"] = execute_transaction(list(NAMES), backend)
        receipt["legacy_preserved"] = package_hashes() == before
        if not receipt["legacy_preserved"]:
            raise RuntimeError("Legacy package hash changed during solar generation")
        receipt["canonical_sha256"] = {name: hashlib.sha256((PROJECT / "Content" / (path.removeprefix("/Game/") + ".uasset")).read_bytes()).hexdigest() for name, path in PATHS.items()}
        receipt["success"] = True
    except Exception as error:
        receipt["failure"] = type(error).__name__ + ": " + str(error)
        rollback_errors = []
        for name in reversed(list(backend.created)):
            try:
                backend.rollback_new(name)
            except Exception as recovery_error:
                rollback_errors.append(name+": "+str(recovery_error))
        receipt["rollback_errors"] = rollback_errors
        receipt["legacy_preserved"] = package_hashes() == before
        if not rollback_errors:
            try:
                receipt["recovery_receipts"] = backend.seal_recovery()
            except Exception as recovery_error:
                receipt["rollback_errors"].append("Recovery seal: "+str(recovery_error))
        raise
    finally:
        receipt["compile_results"] = backend.compile_results
        receipt["shader_statistics"] = backend.shader_statistics
        receipt["source_ownership"] = {name:{key:value for key,value in source.items() if key != "asset"}
                                       for name,source in backend.existing.items()}
        receipt["backups"] = backend.backups
        receipt["rollback_results"] = backend.rollback_results
        target = PROJECT / "Saved/PaxImport" / (run_id + ".json")
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(receipt, indent=2), encoding="utf8")
        unreal.log("[PaxSolarMaterials] " + ("SUCCESS " if receipt["success"] else "FAILED ") + str(target))


if __name__ == "__main__":
    main()

