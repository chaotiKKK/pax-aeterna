# Validated local asset import

`import_assets.py` parses every binary FBX before creating an Editor object or
writing an asset. Every mesh must have three connected LOD models, nonempty
geometry and UVs; ship LOD2 is limited to 5,000 triangles. Texture inputs use the
2048×2048 PNG contract from `Tools/blender/out/asset-manifest.json`.

The source directory defaults to `Tools/blender/out`; `PAX_ASSET_SOURCE_ROOT`
overrides it for diagnostics. Unreal import is isolated in
`/Game/PaxImportStaging/<run-id>`. Only after every staged result validates are
existing meshes duplicated to `/Game/PaxImportBackups/<run-id>` and promoted.
Promotion copies validated LOD data into existing canonical mesh UObjects,
preserving references. Any exception rolls back every touched mesh. Textures
are immutable assets under paths containing their source SHA256 prefix.

The successful import receipt is written to `Saved/PaxImport/<run-id>.json` and
atomically published as `Saved/PaxImport/latest-success.json`. The material
builder reads this receipt to bind the exact texture versions. Existing texture
versions and per-run backup/staging assets are retained as recovery evidence.

Run the import with the existing project Engine commandlet, under the main
worker's process/disk preflight:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  'F:\PaxAeterna\PaxAeterna.uproject' `
  '-ExecutePythonScript=F:/PaxAeterna/Tools/unreal/Import/import_assets.py' `
  -unattended -nosplash -nop4
```

Then run `Tools/unreal/Materials/build_materials.py`. Set `PAX_MATERIAL_DIR` to a
new `/Game/...` directory to compile all seven graphs in isolation before the
canonical material rebuild. `PAX_IMPORT_RECEIPT` can select a specific successful
receipt. Before changing an existing master the builder saves a duplicate under
`/Game/PaxMaterialBackups/<run-id>`.

The real engine failure trial uses the same entry point with two invalid source
directories, catches only the expected validation failure and records hashes of
every `Content/Pax` file before/after:

```text
-ExecutePythonScript=F:/PaxAeterna/Tools/unreal/Import/verify_failed_import.py
```

Expected log: `[PaxImportFailure] PASS`. The detailed proof is kept in
`Saved/PaxImport/failure-proof-<run-id>/proof.json`.

`verify_collision_rollback.py` additionally duplicates a ship into an isolated
`/Game/PaxImportTests/<run-id>` path, adds non-box collision, injects an exception
after promotion and verifies that the actual Editor restores geometry, UVs,
material references, collision primitives and complexity policy. It never
promotes into the canonical ship path. Expected log: `[PaxImportRollback] PASS`.

Portable regression tests (they do not replace real Unreal import/shader tests):

```powershell
python -m unittest discover -s F:\PaxAeterna\Tools\tests -v
```

Tests exercise malformed/missing source preservation using actual temporary
files, binary FBX model/geometry connections, incomplete LOD rejection, staged
validation failure, partial promotion rollback, shader arithmetic dimensions and
runtime parameter reachability in the real material graph builders.
