# Modern Pax local asset sources

The generated assets use original deterministic Python geometry and NumPy texture
recipes. There are no downloaded model/image inputs, provider jobs, costs or added
dependencies. Blender 5.2.1 LTS is the validated DCC.

Run from PowerShell, serially:

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --python-exit-code 1 --python 'F:\PaxAeterna\Tools\blender\build_ships.py'
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --python-exit-code 1 --python 'F:\PaxAeterna\Tools\blender\build_planets.py'
python 'F:\PaxAeterna\Tools\blender\inspect_fbx.py' 'F:\PaxAeterna\Tools\blender\out' --output 'F:\PaxAeterna\Tools\blender\out\fbx-validation.json'
```

`--python-exit-code 1` matters: Blender otherwise exits successfully even when an
uncaught Python exception stopped generation. Inspect the fresh log as well.

The baseline budget failure is preserved in `baseline-budget-validation.json`.
The new policy is checked both before export against Blender's actual triangles
and independently against the exported binary FBX arrays. Each export has exactly
`<base>_LOD0`, `_LOD1`, `_LOD2`; the warships use explicit level recipes that retain
the main hull, bridge, drive pods and batteries, omitting micro-panels at distance.
No pending geometry modifiers remain at export.

`source/*.blend` are editable metre-scale sources. Ships have +X bows and +Z up;
their origins are the common design origin. FBX global metadata uses -Y forward,
Z up, with unit scale 100 (centimetres). The importer should inspect actual bounds
and preserve +X geometry rather than applying an additional guessed 100x scale.
The common asset manifest records exact per-level triangles, dimensions and hashes.

UV0 uses a shared hull atlas: V=0.02..0.48 selects graphite, V=0.52..0.98 selects
ivory armour. This intentionally reuses texture space, rather than being a unique
bake UV. Unreal may generate an additional lightmap UV if required. Planets use
standard equirectangular UV0 with spherical limbs; atmospheric/cloud layers are
owned by Unreal shaders, not embedded as opaque shells in the FBX.

All textures are 2048x2048 PNG:

- `T_PaxHull_BaseColor`: sRGB; shared neutral graphite/ivory panels and vents.
- `T_PaxHull_Normal`: linear tangent-space OpenGL +Y; Unreal flips green on import.
- `T_PaxHull_ORM`: linear R=occlusion, G=roughness, B=metallic.
- `T_PaxPlanet_{Rock,Ocean,Gas}_BaseColor`: sRGB equirectangular surface color.
- `T_PaxPlanet_{Rock,Ocean,Gas}_ORM`: linear material masks.
- `T_PaxPlanet_Normal`: linear shared fine surface normal, OpenGL +Y.
- `T_PaxPlanet_Clouds`: linear grayscale RGB/R cloud opacity mask.

The corner color attribute `Accent` uses R=0 for hull/armour and R=1 for windows,
drive exhaust and recognition strips. Hull and accent occupy at most two slots;
both slots can use the same Unreal hull shader, with faction color applied at
runtime. Station and asteroids now also contain explicit color attributes.

`out/Previews` contains freshly rendered Cycles asset reviews; it demonstrates the
local geometry/material appearance, not Unreal import, packaged play, FPS or
final lighting acceptance. Those stages are validated separately by the root
workflow. The approved close hero ships are the corvette and cruiser; the ark,
station and asteroids remain compatible supporting assets.
