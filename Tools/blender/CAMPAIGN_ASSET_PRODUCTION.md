# Campaign catalogue assets

The original research documents and legacy meshes remain unchanged. The new campaign family is locally generated original geometry and procedural vector/raster art, licensed `LicenseRef-ProjectOriginal`. It uses no paid jobs, third-party models, reference images or downloaded textures. The existing original project PBR atlas is reused only for Industrial hulls and buildings. Organic uses a separate matte green procedural material; Crystalline uses a separate blue faceted coated material. `Accent` vertex color R drives emission at 2.8 in Blender; all meshes retain UV0.

The installed `game-dev` executable was not available on PATH and no corresponding asset-production connector tools were exposed. This task therefore uses the project's existing validated `pax_asset_common.py` FBX/source exporter under the root agent's explicit script-only workflow. The root agent owns all Blender processes, staging/import, native captures and visual acceptance.

## Contract and evidence

`campaign_visual_plan.py` contains engine-free actual vertex/face recipes. It maps the frozen current 57 original hull keys to their explicit racial style (26 Industrial, 16 Organic, 15 Crystalline), all 147 original building keys to their Planet/Orbital/System scopes, and 15 module families to each style (45 modules). Nine racial buildings use their explicit style material; shared buildings use Industrial. Numerical keys come from the append-only catalogue ID lock. Legacy hull IDs 1–5 retain their original assets. Canonical asset paths live in each recipe:

- `/Game/Pax/Ships/Styles/<Style>/SM_<sh_key>`
- `/Game/Pax/Buildings/<Scope>/SM_<building_key>`
- `/Game/Pax/Ships/Modules/<Style>/SM_mod_<family>`

The three LOD triangle ceilings are hulls 10000/4500/1200, buildings 3500/1200/400 and modules 600/250/80. Current pure geometry measurements are at most hulls 5792/3140/924, buildings 2160/736/168 and modules 540/248/76. Blender export independently checks its actual triangulation against those exact source counts. Per-asset receipts contain measured Blender bounds, UVs, material slots, accent ranges, source/FBX hashes and all three geometry hashes. Full Blender production completed successfully under the root agent. Independent `validate_campaign_sources.py` reparsed all 249 actual binary FBX sources and checked UV/color/LOD budgets and hashes, validated compressed Blender headers and sources, and excluded six stale sample receipts. Native import/cook and engine visual acceptance remain separate stages.

The first rendered style sample was explicitly rejected: distinct geometry hashes did not provide enough visual difference. The revised Organic model has broad swept pectoral lobes, a soft central body, rounded carapace growths, luminous veins and a caudal tail; it never reuses the Industrial deck. The revised Crystalline model has a genuinely open hexagonal nexus, six long prism arms and floating facets; its modules are small crystal nodes. The root accepted this revised geometric direction before full production. Seven geometry tests include the broader manta silhouette, an actual projected hole through the crystal centre, closed finite meshes, exact budgets and surface-normal mount orientation. Final engine materials/captures remain the root's acceptance stage.

Hardpoints are stable design slot indices. `hardpoints_m` contains `{slot, position_m, rotation_euler_degrees, scale}`; `core_transform` contains `{position_m, rotation_euler_degrees, scale}`. Euler values are XYZ degrees in the shared Blender-local +X-forward/+Z-up coordinate contract. The generated Unreal adapter maps them to `FRotator(Pitch=Y, Yaw=Z, Roll=X)`. `hardpoints_cm` and `core_cm` remain compatibility coordinates. Crystal mount positions follow individual radial arms; organic positions and local-up orientation follow the actual body/wing surface. Ventrally fitted new cores have roll 180 degrees. Capacity reserves five positions beyond the original hull slots (four researched system slots plus one superstructure slot), bounded by 64; the 42-slot Urkristall therefore has 47 real mounts.

## Explicit batches

Run plain Python without starting Blender to validate coverage and actual budgets:

```powershell
python -B Tools/blender/build_campaign_visuals.py --check-plan
python -B -m unittest discover -s Tools/tests -p test_campaign_visual_plan.py -v
```

The root agent runs Blender only after its process/space gates. Sample first, inspect the images, then approve a full family:

```text
blender -b --python Tools/blender/build_campaign_visuals.py -- --styles Organic,Crystalline --sample --preview --overwrite
blender -b --python Tools/blender/build_campaign_visuals.py -- --styles Industrial --sample --preview
blender -b --python Tools/blender/build_campaign_visuals.py -- --buildings --sample --preview
blender -b --python Tools/blender/build_campaign_visuals.py -- --styles Industrial,Organic,Crystalline --resume
blender -b --python Tools/blender/build_campaign_visuals.py -- --buildings --resume
```

`--styles` builds each original racial hull set plus modules for those styles; `--modules` narrows this to modules. `--only` accepts exact source keys. `--sample` selects representative hulls/modules or one building of each scope. Preview rendering is opt-in. No generation happens without a batch flag. Existing outputs require explicit `--overwrite` or hash-verified `--resume`; the latter verifies the recipe, geometry, source scripts and both existing file hashes. Changed generators need explicit regeneration, including previously accepted samples.

Outputs are isolated in `Tools/blender/campaign-out`, and editable sources in `campaign-source`, preserving category/style subdirectories. FBX basenames and object prefixes are original keys with `_LOD0..2` objects. The raw `campaign-visual-manifest.json` can contain historical sample receipts; use `validate_campaign_sources.py --report Saved/QualityUpgrade/campaign-sources-final.json` for the sealed exact 249-asset admission set. It filters current canonical paths, rejects duplicates/stale recipes, reparses actual binary FBX and checks source/PNG hashes. It never deletes historical sources. `export_campaign_visual_recipes.py [--check]` produces `PaxCampaignStyleRecipes.generated.inl` with only the 57 physical hulls, actual UE transforms and module paths; it loads no assets/JSON at runtime.

## Original UI artwork

The root may run:

```powershell
python -B Tools/art/generate_campaign_ui.py --icons --controls --title
python -B -m unittest discover -s Tools/tests -p test_campaign_ui_art.py -v
```

This generates original UI graphics, but **do not rerun `--title --overwrite` over the final cinematic source**. The final title was generated separately with the host ImageGen tool and copied byte-for-byte from `Tools/art/sources/Pax-Title-Cinematic.png` (SHA-256 `d7f5beddbfb72ebca34ebfa54b3f6351927cf01f4b196cb80be12582720195bc`), 1672×941 RGB. Its exact prompt is in `Pax-Title-Cinematic.exact-prompt.txt`; the earlier procedural title remains `Pax-Title-Procedural-v1.png`. `atlas-manifest.json` binds the final title's source/prompt/file/pixel hashes with no pixel transformations. The other three textures are original procedural art. Research uses 4096×4096 RGBA, 32×32 cells of 128px and stable index `TechId - 1000`; unused cells remain transparent. All 270 original projects have distinct visible raster art with line/category motifs, tier marks and a project constellation. Tests compare all 270 pixel hashes and verify deterministic repeated rendering and stable non-overlapping cells.

The control atlas is 512×512 RGBA, four columns and four rows of 128px. Indices are 0 Galaxy, 1 Planet, 2 Research, 3 Shipyard, 4 Fleet, 5 Battle, 6 Empire, 7 Menu, 8 Pause, 9 Play, 10 Save, 11 Load, 12 Plus, 13 Minus, 14 Focus and 15 Orbit. The 256px frame uses 40px nine-slice margins (`0.15625`) and a transparent centre; UI state tints are applied by the widget. Receipt entries give exact pixel rectangles, UVs, canonical `/Game/Pax/UI` paths, file/pixel hashes and generator provenance. Import UI textures as sRGB, UI group, clamp addressing and no mipmaps. Text labels remain native accessible UI text.

## Native admission

The root runs `Tools/unreal/Import/import_campaign_assets.py` only after system-Python source sealing. It independently rechecks all source SHA values and actual FBX structures, then stages 249 meshes, four UI textures and two independent style masters. Staging folders are unique per canonical path, avoiding same-family module-name collisions between styles. Existing mesh updates use the tested snapshot/copy/rollback backend; preexisting different/unowned fixed-name style masters/UI textures are refused before writes. All other Pax package hashes are protected.

The first native run promoted the new family and correctly rolled it back when canonical material validation found missing package metadata. The local UE API and a root-run isolated metadata probe confirmed that object duplication does not transfer package metadata. Promotion now explicitly tags and saves the canonical material/texture package. The probe passed for both types. Explicit recovery remains strict: it requires the failed-run receipt and actual imported `SourceFile` MD5 provenance for all retained objects; the attempted recovery stopped before writes when that registry data was unavailable. The root selected a fresh full import with the corrected metadata promotion. No recovery check was weakened, and no legacy assets were intentionally changed. Native success, engine screenshots, performance and final packaging must be reported from the root's actual subsequent results.
