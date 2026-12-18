"""Author the campaign combat Niagara library (explosion, impact, engine plume)."""
from __future__ import annotations

import hashlib

import unreal

EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MAT = unreal.MaterialEditingLibrary
TAG = 'PaxCampaignSource'
FOLDER = '/Game/Pax/VFX'
MODULES = {
    'EmitterState': '/Niagara/Modules/Emitter/EmitterState.EmitterState',
    'SpawnBurst': '/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous',
    'SpawnRate': '/Niagara/Modules/Emitter/SpawnRate.SpawnRate',
    'InitializeParticle': '/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle',
    'ParticleState': '/Niagara/Modules/Update/Lifetime/ParticleState.ParticleState',
    'Solver': '/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity',
    'Velocity': '/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity',
}
ENUM_ROOT = '/Niagara/Enums/'
SPARK_VELOCITY = '/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector'


def check(value, description):
    if not value:
        raise RuntimeError(description)
    return value


def fingerprint(value):
    import json
    raw = json.dumps(value, sort_keys=True, ensure_ascii=True, separators=(',', ':')).encode('ascii')
    return hashlib.sha256(raw).hexdigest()


def prop(obj, **fields):
    for name, value in fields.items():
        obj.set_editor_property(name, value)
    return obj


def asset(name, kind, factory, key):
    path = f'{FOLDER}/{name}.{name}'
    if EDITOR.does_asset_exist(path):
        existing = EDITOR.load_asset(path)
        check(isinstance(existing, kind) and EDITOR.get_metadata_tag(existing, TAG) == key,
              f'Conflicting asset or provenance: {path}')
        return existing, False
    return check(TOOLS.create_asset(name, FOLDER, kind, factory), f'Cannot create {path}'), True


def save(item, key):
    EDITOR.set_metadata_tag(item, TAG, key)
    check(EDITOR.save_loaded_asset(item, only_if_is_dirty=False), f'Could not save {item.get_path_name()}')
    return item


def node(material, kind, **fields):
    return prop(MAT.create_material_expression(material, getattr(unreal, 'MaterialExpression' + kind), 0, 0), **fields)


def expr(a, b, port='', output=''):
    check(MAT.connect_material_expressions(a, output, b, port), f'Could not connect material node {port}')


def multiply(material, a, b):
    result = node(material, 'Multiply')
    expr(a, result, 'A')
    expr(b, result, 'B')
    return result


# Additive space effects need some HDR headroom for bloom, but the previous 9x
# boost blew early kill flashes out to pure white across the whole sprite.
HDR_EMISSIVE_BOOST = 4.5

# Per-form radial mask. `falloff` must reach zero at the sprite edge
# (edge distance = max(tiling) / 2), otherwise the quad silhouette shows;
# `focal` opens the centre for the ring band.
SPRITE_FORMS = {
    'Flash': dict(tiling=(.85, 1.), focal=0., falloff=2.7),
    'Spark': dict(tiling=(.96, 1.14), focal=0., falloff=3.05),
    'Ring': dict(tiling=(1., 1.), focal=.36, falloff=46.),
    'Needle': dict(tiling=(.63, 1.68), focal=0., falloff=2.48),
}


def sprite_material_key(form):
    return fingerprint(['campaign-sprite-v9', form])


def sprite_material(form):
    key = sprite_material_key(form)
    material, fresh = asset('M_CampaignFX_' + form, unreal.Material, unreal.MaterialFactoryNew(), key)
    if not fresh:
        return material
    prop(material, shading_model=unreal.MaterialShadingModel.MSM_UNLIT,
         blend_mode=unreal.BlendMode.BLEND_ADDITIVE, used_with_niagara_sprites=True)
    scale_x, scale_y = SPRITE_FORMS[form]['tiling']
    focal = SPRITE_FORMS[form]['focal']
    falloff = SPRITE_FORMS[form]['falloff']
    uv = node(material, 'TextureCoordinate', u_tiling=scale_x, v_tiling=scale_y)
    center = node(material, 'Constant2Vector', r=scale_x * .5, g=scale_y * .5)
    distance = node(material, 'Distance')
    expr(uv, distance, 'A')
    expr(center, distance, 'B')
    offset = node(material, 'Subtract', const_b=focal)
    expr(distance, offset, 'A')
    absolute = node(material, 'Abs')
    expr(offset, absolute)
    scaled = node(material, 'Multiply', const_b=falloff)
    expr(absolute, scaled, 'A')
    inverse = node(material, 'OneMinus')
    expr(scaled, inverse)
    mask = node(material, 'Saturate')
    expr(inverse, mask)
    age = node(material, 'ParticleRelativeTime')
    fade = node(material, 'OneMinus')
    expr(age, fade)
    intensity = multiply(material, mask, fade)
    palette = node(material, 'ParticleColor')
    color = multiply(material, palette, intensity)
    boost = node(material, 'Multiply')
    expr(color, boost, 'A')
    expr(node(material, 'Constant', r=HDR_EMISSIVE_BOOST), boost, 'B')
    check(MAT.connect_material_property(boost, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR), 'Missing emissive link')
    MAT.recompile_material(material)
    return save(material, key)


def preflight():
    for name in ('FXConverterUtilitiesLibrary', 'NiagaraSystemFactoryNew', 'NiagaraEffectTypeFactoryNew',
                 'NiagaraSpriteRendererProperties'):
        check(hasattr(unreal, name), f'Unreal editor does not export {name}; enable Niagara and CascadeToNiagaraConverter')
    for path in (*MODULES.values(), SPARK_VELOCITY):
        check(unreal.FXConverterUtilitiesLibrary.create_asset_data(path).is_valid(),
              f'Installed engine Niagara module missing: {path}')


def effect_type():
    key = fingerprint(['campaign-scalability-v2'])
    effect, fresh = asset('NET_Campaign_LocalCombat', unreal.NiagaraEffectType,
                          unreal.NiagaraEffectTypeFactoryNew(), key)
    if fresh:
        # The battle camera zooms out to 45 m, so distance culling must not erase
        # the far half of the zoom band.
        classification = prop(unreal.NiagaraSystemScalabilitySettings(), cull_by_distance=True,
                              max_distance=60000., cull_max_instance_count=True, max_instances=96,
                              cull_per_system_max_instance_count=True, max_system_instances=64)
        prop(effect, system_scalability_settings=prop(unreal.NiagaraSystemScalabilitySettingsArray(),
                                                     settings=[classification]))
        save(effect, key)
    return effect


def add_emitter(context, name, recipe, material):
    fx = unreal.FXConverterUtilitiesLibrary
    execution = unreal.ScriptExecutionCategory
    emitter = check(context.add_empty_emitter(name), f'Niagara emitter did not initialize: {name}')
    emitter.set_sim_target(unreal.NiagaraSimTarget.CPU_SIM)
    emitter.set_local_space(True)

    def module(label, location, version=None):
        script = fx.create_asset_data(MODULES[label])
        args = unreal.CreateScriptContextArgs(script, version) if version else unreal.CreateScriptContextArgs(script)
        return check(emitter.find_or_add_module_script(label, args, location), f'{label} module could not be added')

    def enum(key, member):
        return fx.create_script_input_enum(f'{ENUM_ROOT}{key}.{key}', member)

    state = module('EmitterState', execution.EMITTER_UPDATE, [1, 0])
    state.set_parameter('Life Cycle Mode', enum('ENiagaraEmitterLifeCycleMode', 'Self'))
    state.set_parameter('Loop Behavior', enum('ENiagara_EmitterStateOptions', 'Infinite' if recipe.get('rate') else 'Once'))
    state.set_parameter('Inactive Response',
                        enum('ENiagaraInactiveMode', 'Complete (Let Particles Finish then Kill Emitter)'))
    delay = float(recipe.get('delay', 0.))
    # The emitter outlives its last particle so nothing pops at the tail.
    emitter_tail_margin = .05
    state.set_parameter('Loop Duration', fx.create_script_input_float(
        1. if recipe.get('rate') else recipe['life'] + delay + emitter_tail_margin))
    if recipe.get('rate'):
        spawn = module('SpawnRate', execution.EMITTER_UPDATE, [1, 1])
        spawn.set_parameter('SpawnRate', fx.create_script_input_float(recipe['rate']))
    else:
        burst = module('SpawnBurst', execution.EMITTER_UPDATE, [1, 1])
        burst.set_parameter('Spawn Time', fx.create_script_input_float(delay))
        burst.set_parameter('Spawn Count', fx.create_script_input_int(recipe['particles']))
    initialize = module('InitializeParticle', execution.PARTICLE_SPAWN)
    initialize.set_parameter('Lifetime', fx.create_script_input_float(recipe['life']))
    initialize.set_parameter('Color', fx.create_script_input_linear_color(unreal.LinearColor(*recipe['color'], 1.)))
    emitter.set_parameter_directly('Particles.Color',
                                  fx.create_script_input_linear_color(unreal.LinearColor(*recipe['color'], 1.)),
                                  execution.PARTICLE_SPAWN)
    emitter.set_parameter_directly('Particles.SpriteSize', fx.create_script_input_vec2(unreal.Vector2D(*recipe['size'])),
                                   execution.PARTICLE_SPAWN)
    module('ParticleState', execution.PARTICLE_UPDATE)
    if recipe.get('velocity'):
        velocity = module('Velocity', execution.PARTICLE_SPAWN, [1, 2])
        distribution = fx.create_asset_data(SPARK_VELOCITY)
        dynamic = fx.create_script_context(unreal.CreateScriptContextArgs(distribution))
        for selector, index in (('Minimum', 0), ('Maximum', 1)):
            dynamic.set_parameter(selector, fx.create_script_input_vector(unreal.Vector(*recipe['velocity'][index])))
        velocity.set_parameter('Velocity', fx.create_script_input_dynamic(dynamic, unreal.NiagaraScriptInputType.VEC3))
        module('Solver', execution.PARTICLE_UPDATE)
    renderer = prop(unreal.NiagaraSpriteRendererProperties(), material=material)
    emitter.add_renderer('Campaign_Sprite', renderer)


# Kill palettes per weapon family. Same authored geometry, different colour
# identity, so the destruction still reads as one effect family.
# Hues are spread over the wheel, not just over the warm corner: gold (kinetic
# impact) / cyan (energy) / green (plasma) / violet (antimatter torpedo). The old
# warm pair (kinetic cream vs torpedo orange) sat 14 degrees apart and collapsed to
# one colour once the flash decayed, so the family only read in the ignition frame.
# Each family also carries its own ember colour, which is what is left in the tail.
KILL_PALETTES = {
    'Kinetic': dict(core=(1., .96, .88), glow=(1., .78, .44), spark=(1., .66, .32),
                    ember=(.98, .74, .38)),
    'Energy': dict(core=(.82, .96, 1.), glow=(.34, .70, 1.), spark=(.45, .82, 1.),
                   ember=(.28, .60, 1.)),
    'Plasma': dict(core=(.86, 1., .82), glow=(.36, 1., .28), spark=(.55, 1., .35),
                   ember=(.30, .92, .30)),
    'Torpedo': dict(core=(.93, .84, 1.), glow=(.68, .30, 1.), spark=(.80, .46, 1.),
                    ember=(.62, .28, 1.)),
}


def explosion_specs(core, glow, spark, glow_size=2200., ember=(.72, .45, .28), glow_life=.9, flash_size=1500.):
    """Sizes are authored in centimetres before the component scale (up to 3.75x),
    so the whole kill stays a ship-sized detonation instead of a background disc.
    The kill point sits behind backdrop geometry in the harness, so it carries no
    hard ring: only an edgeless bloom plus the debris spray."""
    return [
        dict(form='Flash', life=.5, size=(flash_size, flash_size), particles=1, color=core),
        # Radially bounded bloom: it has to stay inside the ripple annulus at every
        # distance, so the glow may never fill the ring interior. Its colour outlives
        # the flash, which is what keeps the family readable in the tail frames.
        dict(form='Flash', life=glow_life, size=(glow_size, glow_size), particles=1, color=glow, delay=.02),
        dict(form='Spark', life=1.2, size=(70., 56.), particles=60, color=spark,
             velocity=((-2100., -2100., -240.), (2100., 2100., 240.))),
        # Burning ember on the impact point: it outlives the flash so the hot spot of
        # the frame stays on the kill instead of drifting to a backdrop body, and it
        # gives the wreck a readable afterglow at every zoom.
        dict(form='Spark', life=2.6, size=(44., 44.), particles=1, color=ember),
    ]


def recipes():
    fire = (1., .46, .14)
    yield 'NS_Campaign_Explosion', explosion_specs((1., .9, .74), (1., .58, .26), fire), 2600.
    for family, tint in KILL_PALETTES.items():
        yield f'NS_Campaign_Explosion_{family}', \
            explosion_specs(tint['core'], tint['glow'], tint['spark'], 3600., tint['ember'], 2.4, 1500.), 2600.
        # The particle size is authored in world centimetres and does not follow the
        # spawn scale, so the near framing needs its own smaller authored tier instead
        # of a component scale the system ignores.
        yield f'NS_Campaign_Explosion_{family}_Near', \
            explosion_specs(tint['core'], tint['glow'], tint['spark'], 900., tint['ember'], 2.4, 420.), 1200.
    # The ISS vignette is framed in centimetres around a roughly one-metre hull.
    # World-sized sprites need their own authored dimensions and velocities.
    yield 'NS_Title_HullRupture', [
        dict(form='Flash', life=.19, size=(128., 94.), particles=1, color=(1., .76, .38)),
        dict(form='Flash', life=.38, size=(168., 116.), particles=1, color=(.52, .12, .027), delay=.03),
        dict(form='Spark', life=.61, size=(12., 8.), particles=22, color=(1., .67, .23),
             velocity=((-247., -255., -160.), (247., 255., 207.))),
        dict(form='Spark', life=.92, size=(16., 11.), particles=7, color=(.85, .26, .06), delay=.08,
             velocity=((-136., -143., -96.), (136., 143., 124.))),
    ], 230.
    yield 'NS_Campaign_Impact', [
        dict(form='Flash', life=.3, size=(430., 430.), particles=1, color=(1., .96, .88)),
        dict(form='Spark', life=.72, size=(120., 96.), particles=14, color=(1., .62, .24),
             velocity=((-680., -680., -90.), (680., 680., 90.))),
        dict(form='Spark', life=2.6, size=(34., 34.), particles=1, color=(.78, .48, .30)),
        # No authored ring: the kill's single shock front is the instanced ripple
        # disc in PaxCombatFeedbackVisuals. Two rings on screen at once (one baked in
        # here, one instanced) read as a double detonation and fight in the analysis.
    ], 1600.
    # Cool, ring-led language so a shield holding reads at a glance instead of
    # looking like hull damage. No debris: nothing breaks, the barrier deflects.
    shield = (.5, .86, 1.)
    yield 'NS_Campaign_ShieldImpact', [
        # A long-lived, wide front so the shockwave can be followed frame by frame
        # instead of vanishing between two screenshot readbacks.
        # One barrier flash and the deflect sparks. The expanding barrier front is
        # the instanced ripple disc, not a second and third baked ring: three
        # concentric fronts on one impact made the shock front impossible to follow.
        # A barrier front wide enough to read at 700 cm: the shield answer used to be a
        # 50 px dot in the close-up instead of a ring around the impact.
        dict(form='Flash', life=.7, size=(1400., 1400.), particles=1, color=(.12, .5, 1.)),
        dict(form='Flash', life=.3, size=(320., 320.), particles=1, color=shield),
        dict(form='Spark', life=.9, size=(95., 74.), particles=10, color=(.55, .9, 1.),
             velocity=((-560., -560., -70.), (560., 560., 70.))),
        # A dim, long-lived spark at the anchor keeps the system alive for the whole
        # capture series (11 frames = 2,2 s). Without it the shield impact expired
        # after four frames and its series thinned out to zeros.
        # Warm ember rather than a cool one: the barrier body itself is cool, so only a
        # warm hot spot keeps the frame's hot region on the kill and the measurement
        # anchor there for the whole series.
        dict(form='Spark', life=2.6, size=(30., 30.), particles=1, color=(.62, .40, .26)),
    ], 1800.
    yield 'NS_Campaign_Engine', [
        dict(form='Spark', life=.42, size=(260., 170.), rate=22., color=(.42, .7, 1.),
             velocity=((-1900., -120., -120.), (-900., 120., 120.))),
        dict(form='Flash', life=.26, size=(220., 220.), rate=26., color=(.62, .84, 1.)),
    ], 2600.


def build():
    scalability = effect_type()
    palette = {form: sprite_material(form) for form in ('Flash', 'Needle', 'Spark', 'Ring')}
    rows = []
    for name, specs, bounds in recipes():
        key = fingerprint(['campaign-particles-v1', name, specs])
        system, fresh = asset(name, unreal.NiagaraSystem, unreal.NiagaraSystemFactoryNew(), key)
        if fresh:
            box = unreal.Box(unreal.Vector(-bounds, -bounds, -bounds), unreal.Vector(bounds, bounds, bounds))
            prop(system, effect_type=scalability, bFixedBounds=True, fixed_bounds=box,
                 max_pool_size=16, pool_prime_size=0)
            context = check(unreal.FXConverterUtilitiesLibrary.create_system_conversion_context(system),
                            'No Niagara graph context')
            try:
                for index, spec in enumerate(specs):
                    add_emitter(context, f'Pax_{spec["form"]}_{index + 1}', spec, palette[spec['form']])
                context.finalize()
            finally:
                context.cleanup()
            save(system, key)
        rows.append({'path': system.get_path_name(), 'emitters': len(specs),
                     'sprites': sum(spec.get('particles', int(spec.get('rate', 0))) for spec in specs)})
    return rows


if __name__ == '__main__':
    preflight()
    rows = build()
    print('PaxCampaignNiagara authored/verified', len(rows), 'systems')
    for row in rows:
        print('PaxCampaignNiagara', row['path'], 'emitters', row['emitters'], 'sprites', row['sprites'])
