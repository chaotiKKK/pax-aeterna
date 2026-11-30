"""Author the project's small, CPU Niagara one-shots through the installed editor API."""
from __future__ import annotations

import hashlib
import json

import unreal

EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MAT = unreal.MaterialEditingLibrary
TAG = 'PaxSurvivalSource'
MODULES = {
    'EmitterState': '/Niagara/Modules/Emitter/EmitterState.EmitterState',
    'SpawnBurst': '/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous',
    'InitializeParticle': '/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle',
    'ParticleState': '/Niagara/Modules/Update/Lifetime/ParticleState.ParticleState',
    'Solver': '/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity',
    'Velocity': '/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity',
}
ENUM_ROOT = '/Niagara/Enums/'
SPARK_VELOCITY = '/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector'
LEGACY_VIEW_DISTANCE_CM = 5500
COLORS = {'Ballistic': (1.,.38,.105), 'Electric': (.26,.75,1.),
          'Crystal': (.77,.45,1.), 'Heavy': (1.,.29,.16)}


def check(value, description):
    if not value:
        raise RuntimeError(description)
    return value


def fingerprint(value):
    data=json.dumps(value,sort_keys=True,ensure_ascii=True,separators=(',', ':')).encode('ascii')
    return hashlib.sha256(data).hexdigest()


def prop(obj, **fields):
    for name,value in fields.items():
        obj.set_editor_property(name,value)
    return obj


def asset(name, directory, kind, factory, key, equivalent_key=None):
    path=f'{directory}/{name}.{name}'
    if EDITOR.does_asset_exist(path):
        existing=EDITOR.load_asset(path)
        accepted=(key,equivalent_key) if equivalent_key else (key,)
        check(isinstance(existing,kind) and EDITOR.get_metadata_tag(existing,TAG) in accepted,
              f'Conflicting asset or provenance: {path}')
        return existing,False
    return check(TOOLS.create_asset(name,directory,kind,factory),f'Cannot create {path}'),True


def save(item, key):
    EDITOR.set_metadata_tag(item,TAG,key)
    check(EDITOR.save_loaded_asset(item,only_if_is_dirty=False),f'Could not save {item.get_path_name()}')
    return item


def node(material, kind, **fields):
    return prop(MAT.create_material_expression(material,getattr(unreal,'MaterialExpression'+kind),0,0),**fields)


def expr(a, b, port='', output=''):
    check(MAT.connect_material_expressions(a,output,b,port), f'Could not connect material node {port}')


def multiply(material, a, b):
    result=node(material,'Multiply')
    expr(a,result,'A'); expr(b,result,'B')
    return result


def sprite_material(directory, form):
    key=fingerprint(['sector-survival-sprite-v1',form])
    material,fresh=asset('M_SurvivalFX_'+form,directory,unreal.Material,unreal.MaterialFactoryNew(),key)
    if not fresh:
        return material
    prop(material, shading_model=unreal.MaterialShadingModel.MSM_UNLIT,
         blend_mode=unreal.BlendMode.BLEND_ADDITIVE, used_with_niagara_sprites=True)
    scale_x,scale_y,focal,falloff={'Flash':(.85,1.,0.,2.3),'Needle':(.63,1.68,0.,2.48),
        'Spark':(.96,1.14,0.,3.05),'Ring':(1.,1.,.33,20.),'Shield':(1.,1.,.38,15.5)}[form]
    uv=node(material,'TextureCoordinate',u_tiling=scale_x,v_tiling=scale_y)
    center=node(material,'Constant2Vector',r=scale_x*.5,g=scale_y*.5)
    distance=node(material,'Distance'); expr(uv,distance,'A'); expr(center,distance,'B')
    offset=node(material,'Subtract',const_b=focal); expr(distance,offset,'A')
    absolute=node(material,'Abs'); expr(offset,absolute)
    scaled=node(material,'Multiply',const_b=falloff); expr(absolute,scaled,'A')
    inverse=node(material,'OneMinus'); expr(scaled,inverse)
    mask=node(material,'Saturate'); expr(inverse,mask)
    age=node(material,'ParticleRelativeTime')
    fade=node(material,'OneMinus'); expr(age,fade)
    intensity=multiply(material,mask,fade)
    palette=node(material,'ParticleColor')
    color=multiply(material,palette,intensity)
    check(MAT.connect_material_property(color,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR),'Missing emissive link')
    check(MAT.connect_material_property(intensity,'',unreal.MaterialProperty.MP_OPACITY),'Missing FX alpha link')
    MAT.recompile_material(material)
    return save(material,key)


def preflight():
    names=('FXConverterUtilitiesLibrary','NiagaraSystemFactoryNew','NiagaraEffectTypeFactoryNew','NiagaraSpriteRendererProperties')
    for name in names:
        check(hasattr(unreal,name), f'Unreal editor does not export {name}; enable Niagara and CascadeToNiagaraConverter for this commandlet')
    for path in (*MODULES.values(), SPARK_VELOCITY):
        script=unreal.FXConverterUtilitiesLibrary.create_asset_data(path)
        check(script.is_valid(),f'Installed engine Niagara module missing: {path}')


def distance_effect_key(policy):
    return fingerprint(['sector-survival-scalability-v1',[policy['cullDistanceCm'],policy['maxPoolSize']]])


def effect_type(folder, policy):
    opts=[policy['cullDistanceCm'],policy['maxPoolSize']]
    key=distance_effect_key(policy)
    effect,fresh=asset('NET_Survival_LocalCombat',folder,unreal.NiagaraEffectType,unreal.NiagaraEffectTypeFactoryNew(),key)
    if fresh:
        classification=prop(unreal.NiagaraSystemScalabilitySettings(), cull_by_distance=True,
                            max_distance=float(opts[0]), cull_max_instance_count=True,max_instances=72,
                            cull_per_system_max_instance_count=True,max_system_instances=opts[1])
        envelope=prop(unreal.NiagaraSystemScalabilitySettingsArray(), settings=[classification])
        prop(effect,system_scalability_settings=envelope)
        save(effect,key)
    return effect


def add_emitter(context, name, recipe, material):
    fx=unreal.FXConverterUtilitiesLibrary
    execution=unreal.ScriptExecutionCategory
    emitter=check(context.add_empty_emitter(name),f'Niagara emitter did not initialize: {name}')
    emitter.set_sim_target(unreal.NiagaraSimTarget.CPU_SIM)
    emitter.set_local_space(True)

    def module(label, location, version=None):
        script=fx.create_asset_data(MODULES[label])
        args=unreal.CreateScriptContextArgs(script,version) if version else unreal.CreateScriptContextArgs(script)
        return check(emitter.find_or_add_module_script(label,args,location),f'{label} module could not be added')

    def enum(key, member):
        return fx.create_script_input_enum(f'{ENUM_ROOT}{key}.{key}',member)

    state=module('EmitterState',execution.EMITTER_UPDATE,[1,0])
    state.set_parameter('Life Cycle Mode',enum('ENiagaraEmitterLifeCycleMode','Self'))
    state.set_parameter('Loop Behavior',enum('ENiagara_EmitterStateOptions','Once'))
    state.set_parameter('Inactive Response',enum('ENiagaraInactiveMode','Complete (Let Particles Finish then Kill Emitter)'))
    state.set_parameter('Loop Duration',fx.create_script_input_float(recipe['life']+.025))
    burst=module('SpawnBurst',execution.EMITTER_UPDATE,[1,1])
    burst.set_parameter('Spawn Time',fx.create_script_input_float(0.))
    burst.set_parameter('Spawn Count',fx.create_script_input_int(recipe['particles']))
    initialize=module('InitializeParticle',execution.PARTICLE_SPAWN)
    initialize.set_parameter('Lifetime',fx.create_script_input_float(recipe['life']))
    emitter.set_parameter_directly('Particles.Color',fx.create_script_input_linear_color(unreal.LinearColor(*recipe['color'],1.)),execution.PARTICLE_SPAWN)
    emitter.set_parameter_directly('Particles.SpriteSize',fx.create_script_input_vec2(unreal.Vector2D(*recipe['size'])),execution.PARTICLE_SPAWN)
    module('ParticleState',execution.PARTICLE_UPDATE)
    if recipe.get('velocity'):
        velocity=module('Velocity',execution.PARTICLE_SPAWN,[1,2])
        distribution=fx.create_asset_data(SPARK_VELOCITY)
        dynamic=fx.create_script_context(unreal.CreateScriptContextArgs(distribution))
        for selector,index in (('Minimum',0),('Maximum',1)):
            dynamic.set_parameter(selector,fx.create_script_input_vector(unreal.Vector(*recipe['velocity'][index])))
        velocity.set_parameter('Velocity',fx.create_script_input_dynamic(dynamic,unreal.NiagaraScriptInputType.VEC3))
        module('Solver',execution.PARTICLE_UPDATE)
    renderer=prop(unreal.NiagaraSpriteRendererProperties(),material=material)
    emitter.add_renderer('Survival_Sprite',renderer)


def recipes():
    for family,color in COLORS.items():
        heavy=family=='Heavy'
        muzzle=dict(form='Flash' if family in ('Ballistic','Heavy') else 'Needle', life=.105 if heavy else .072,
                    size=(58.,42.) if heavy else (44.,30.),particles=1,color=color)
        spark=dict(form='Spark',life=.19 if heavy else .115,size=(27.,21.) if heavy else (18.,14.),particles=7 if heavy else 4,
                   color=color,velocity=((-240.,-240.,-16.),(240.,240.,16.)))
        ring=dict(form='Ring',life=.23 if heavy else .135,size=(108.,108.) if heavy else (67.,67.),particles=1,color=color)
        yield 'NS_Survival_Muzzle_'+family, [muzzle]
        yield 'NS_Survival_Impact_'+family, [spark,ring]
    yield 'NS_Survival_Shield', [dict(form='Shield',life=.18,size=(135.,135.),particles=1,color=(.30,.87,1.))]
    yield 'NS_Survival_Tracer', [dict(form='Needle',life=.067,size=(48.,12.),particles=1,color=(.60,.89,1.))]


def detail_recipes():
    """Additive high-count variants; the original ten systems keep their provenance."""
    for family,color in COLORS.items():
        yield 'NS_Survival_MuzzleDetail_'+family, [
            dict(form='Flash',life=.09,size=(64.,48.),particles=1,color=color),
            dict(form='Spark',life=.18,size=(22.,17.),particles=10,color=color,
                 velocity=((-330.,-330.,-26.),(330.,330.,26.))),
            dict(form='Needle',life=.26,size=(38.,24.),particles=3,color=color,
                 velocity=((30.,30.,8.),(110.,110.,34.))),
        ]
        yield 'NS_Survival_ImpactDetail_'+family, [
            dict(form='Spark',life=.24,size=(26.,20.),particles=14,color=color,
                 velocity=((-430.,-430.,-42.),(430.,430.,42.))),
            dict(form='Ring',life=.30,size=(118.,118.),particles=1,color=color),
            dict(form='Flash',life=.12,size=(72.,72.),particles=1,color=color),
        ]
        yield 'NS_Survival_Trail_'+family, [
            dict(form='Needle',life=.17,size=(44.,10.),particles=1,color=color),
        ]
        yield 'NS_Survival_Death_'+family, [
            dict(form='Flash',life=.26,size=(176.,176.),particles=1,color=color),
            dict(form='Ring',life=.46,size=(196.,196.),particles=1,color=color),
            dict(form='Spark',life=.58,size=(32.,25.),particles=22,color=color,
                 velocity=((-610.,-610.,-68.),(610.,610.,68.))),
        ]
    yield 'NS_Survival_Ambient_Dust', [
        dict(form='Spark',life=.9,size=(9.,9.),particles=12,color=(.35,.62,.78),
             velocity=((-28.,-28.,-5.),(28.,28.,5.))),
    ]


def build(root, policy):
    folder=root+'/VFX'
    scalability=effect_type(folder,policy)
    palette={form:sprite_material(folder,form) for form in ('Flash','Needle','Spark','Ring','Shield')}
    graph_policy={option:value for option,value in policy.items() if option!='cullDistanceCm'}
    rows=[]
    for name,specs in list(recipes())+list(detail_recipes()):
        key=fingerprint(['sector-survival-particles-v2',name,specs,graph_policy])
        # Original graphs recorded the old shared EffectType distance in their provenance.
        old_key=fingerprint(['sector-survival-particles-v1',name,specs,
                            {**graph_policy,'cullDistanceCm':LEGACY_VIEW_DISTANCE_CM}])
        system,fresh=asset(name,folder,unreal.NiagaraSystem,unreal.NiagaraSystemFactoryNew(),key,old_key)
        if fresh:
            limit=float(policy['boundsCm'])
            bounds=unreal.Box(unreal.Vector(-limit,-limit,-limit),unreal.Vector(limit,limit,limit))
            prop(system, effect_type=scalability, bFixedBounds=True, fixed_bounds=bounds,
                 max_pool_size=policy['maxPoolSize'],pool_prime_size=0)
            context=check(unreal.FXConverterUtilitiesLibrary.create_system_conversion_context(system),'No Niagara graph context')
            try:
                for index,spec in enumerate(specs):
                    add_emitter(context,f'Pax_{spec["form"]}_{index+1}',spec,palette[spec['form']])
                context.finalize()
            finally:
                context.cleanup()
            save(system,key)
        rows.append({'path':system.get_path_name(),'cpuEmitterCount':len(specs),'oneShotMaxLifetimeSeconds':max(row['life'] for row in specs),
            'spawnedSprites':sum(row['particles'] for row in specs),'pool':policy['maxPoolSize'],'maxDistanceCm':policy['cullDistanceCm']})
    return rows
