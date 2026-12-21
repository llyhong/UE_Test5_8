import json
import unreal as ue

ROOT = '/Game/_Demo/PCG/Chopping'
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MAT = ue.MaterialEditingLibrary
FX = ue.FXConverterUtilitiesLibrary
CATEGORY = ue.ScriptExecutionCategory
INPUT = ue.NiagaraScriptInputType


def save(asset):
    assert ue.EditorAssetLibrary.save_loaded_asset(asset, False), asset.get_path_name()


def args(path, version=None):
    data = FX.create_asset_data(path)
    assert data.is_valid(), path
    return ue.CreateScriptContextArgs(data, version) if version else ue.CreateScriptContextArgs(data)


def parameter(module, name, value):
    assert module.set_parameter(name, value), name


def random_vector(low, high):
    context = FX.create_script_context(args('/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector'))
    parameter(context, 'Minimum', FX.create_script_input_vector(ue.Vector(*low)))
    parameter(context, 'Maximum', FX.create_script_input_vector(ue.Vector(*high)))
    return FX.create_script_input_dynamic(context, INPUT.VEC3)


def leaf_material():
    path = ROOT + '/M_FallingLeaf'
    material = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else TOOLS.create_asset('M_FallingLeaf', ROOT, ue.Material, ue.MaterialFactoryNew())
    MAT.delete_all_material_expressions(material)
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property('two_sided', True)
    material.set_editor_property('used_with_niagara_sprites', True)
    uv = MAT.create_material_expression(material, ue.MaterialExpressionTextureCoordinate, -600, 0)
    mask = MAT.create_material_expression(material, ue.MaterialExpressionCustom, -350, 0)
    mask.set_editor_property('code', 'float2 p = UV * 2 - 1; return saturate((pow(saturate(1 - abs(p.x)), 0.65) * 0.5 - abs(p.y)) * 18);')
    mask.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT1)
    uv_input = ue.CustomInput()
    uv_input.set_editor_property('input_name', 'UV')
    mask.set_editor_property('inputs', [uv_input])
    assert MAT.connect_material_expressions(uv, '', mask, 'UV')
    color = MAT.create_material_expression(material, ue.MaterialExpressionParticleColor, -350, 200)
    assert MAT.connect_material_property(mask, '', ue.MaterialProperty.MP_OPACITY_MASK)
    assert MAT.connect_material_property(color, 'RGB', ue.MaterialProperty.MP_EMISSIVE_COLOR)
    MAT.recompile_material(material)
    save(material)
    return material


def leaf_system(name, count, material):
    path = ROOT + '/' + name
    if ue.EditorAssetLibrary.does_asset_exist(path):
        return ue.load_asset(path)
    system = TOOLS.create_asset(name, ROOT, ue.NiagaraSystem, ue.NiagaraSystemFactoryNew())
    context = FX.create_system_conversion_context(system)
    try:
        emitter = context.add_empty_emitter('FallingLeaves')
        emitter.set_local_space(False)
        emitter.set_sim_target(ue.NiagaraSimTarget.CPU_SIM)

        def module(label, path, stage, version=None):
            return emitter.find_or_add_module_script(label, args(path, version), stage)

        state = module('EmitterState', '/Niagara/Modules/Emitter/EmitterState.EmitterState', CATEGORY.EMITTER_UPDATE, [1, 0])
        parameter(state, 'Life Cycle Mode', FX.create_script_input_enum('/Niagara/Enums/ENiagaraEmitterLifeCycleMode.ENiagaraEmitterLifeCycleMode', 'Self'))
        parameter(state, 'Loop Behavior', FX.create_script_input_enum('/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions', 'Once'))
        parameter(state, 'Loop Duration', FX.create_script_input_float(3.2))
        parameter(state, 'Inactive Response', FX.create_script_input_enum('/Niagara/Enums/ENiagaraInactiveMode.ENiagaraInactiveMode', 'Complete (Let Particles Finish then Kill Emitter)'))
        burst = module('LeafBurst', '/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous', CATEGORY.EMITTER_UPDATE, [1, 1])
        parameter(burst, 'Spawn Count', FX.create_script_input_int(count))
        parameter(burst, 'Spawn Time', FX.create_script_input_float(0.0))
        initialize = module('InitializeParticle', '/Niagara/Modules/Spawn/Initialization/V2/InitializeParticle.InitializeParticle', CATEGORY.PARTICLE_SPAWN)
        parameter(initialize, 'Lifetime', FX.create_script_input_float(3.2))
        parameter(initialize, 'Color Mode', FX.create_script_input_enum('/Niagara/Enums/ENiagara_ColorInitializationMode.ENiagara_ColorInitializationMode', 'Direct Set'))
        parameter(initialize, 'Color', FX.create_script_input_linear_color(ue.LinearColor(0.16, 0.4, 0.06, 1.0)))
        parameter(initialize, 'Sprite Size Mode', FX.create_script_input_enum('/Niagara/Enums/ENiagara_SizeScaleMode.ENiagara_SizeScaleMode', 'Uniform'))
        parameter(initialize, 'Uniform Sprite Size', FX.create_script_input_float(14.0))
        launch = module('LeafScatter', '/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity', CATEGORY.PARTICLE_SPAWN, [1, 2])
        parameter(launch, 'Velocity', random_vector((-100, -100, -15), (100, 100, 65)))
        parameter(launch, 'Rotation Coordinate Space', FX.create_script_input_enum('/Niagara/Enums/ENiagaraCoordinateSpace.ENiagaraCoordinateSpace', 'World'))
        module('ParticleState', '/Niagara/Modules/Update/Lifetime/ParticleState.ParticleState', CATEGORY.PARTICLE_UPDATE, [1, 1])
        gravity = module('LeafGravity', '/Niagara/Modules/Update/Forces/GravityForce.GravityForce', CATEGORY.PARTICLE_UPDATE)
        parameter(gravity, 'Gravity', FX.create_script_input_vector(ue.Vector(0, 0, -180)))
        drag = module('LeafDrag', '/Niagara/Modules/Update/Forces/Drag.Drag', CATEGORY.PARTICLE_UPDATE)
        parameter(drag, 'Drag', FX.create_script_input_float(0.7))
        module('SolveForcesAndVelocity', '/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity', CATEGORY.PARTICLE_UPDATE)
        renderer = ue.NiagaraSpriteRendererProperties()
        renderer.set_editor_property('material', material)
        emitter.add_renderer('LeafSprites', renderer)
        context.finalize()
        save(system)
    finally:
        context.cleanup()
    return system


def chop_mark_material():
    path = ROOT + '/M_TreeChopMark'
    material = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else TOOLS.create_asset('M_TreeChopMark', ROOT, ue.Material, ue.MaterialFactoryNew())
    MAT.delete_all_material_expressions(material)
    material.set_editor_property('material_domain', ue.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    uv = MAT.create_material_expression(material, ue.MaterialExpressionTextureCoordinate, -900, 0)
    parameters = {}
    for index, (name, value) in enumerate([('MarkProgress', 0.333333), ('MarkDepthStrength', 0.8), ('MarkOpacity', 1.0)]):
        node = MAT.create_material_expression(material, ue.MaterialExpressionScalarParameter, -900, 180 + index * 130)
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', value)
        parameters[name] = node
    shape = ('float2 p = UV.yx * 2 - 1; float progress = saturate(MarkProgress); '
             'float width = lerp(0.50, 0.94, progress); float height = lerp(0.12, 0.48, progress); '
             'float grain = sin(p.x * 83 + sin(p.x * 31) * 2) * 0.012; '
             'float ridge = max(0, 1 - pow(abs(p.x) / width, 1.4)) * height + grain; '
             'float edge = ridge - abs(p.y + p.x * 0.06); ')
    codes = [
        (ue.MaterialProperty.MP_OPACITY, ue.CustomMaterialOutputType.CMOT_FLOAT1,
         shape + 'return saturate(edge * 70) * saturate((width - abs(p.x)) * 60) * MarkOpacity;'),
        (ue.MaterialProperty.MP_BASE_COLOR, ue.CustomMaterialOutputType.CMOT_FLOAT3,
         shape + 'float core = saturate(edge / max(ridge * 0.3, 0.015)); '
         'float fibers = 0.92 + sin(p.x * 76 + p.y * 12) * 0.08; '
         'return lerp(float3(0.055, 0.020, 0.008), float3(0.48, 0.255, 0.085) * fibers, core);'),
        (ue.MaterialProperty.MP_NORMAL, ue.CustomMaterialOutputType.CMOT_FLOAT3,
         shape + 'float depth = saturate(MarkDepthStrength) * lerp(0.25, 1, progress); '
         'float bevel = saturate(1 - edge / max(ridge * 0.8, 0.015)); '
         'return normalize(float3(-sign(p.y) * depth * bevel * 0.9, -sign(p.x) * depth * 0.22, 1));'),
    ]
    for index, (prop, output_type, code) in enumerate(codes):
        node = MAT.create_material_expression(material, ue.MaterialExpressionCustom, -360, index * 230)
        node.set_editor_property('code', code)
        node.set_editor_property('output_type', output_type)
        names = ['UV'] + list(parameters)
        inputs = []
        for name in names:
            input_value = ue.CustomInput()
            input_value.set_editor_property('input_name', name)
            inputs.append(input_value)
        node.set_editor_property('inputs', inputs)
        assert MAT.connect_material_expressions(uv, '', node, 'UV')
        for name, parameter_node in parameters.items():
            assert MAT.connect_material_expressions(parameter_node, '', node, name)
        assert MAT.connect_material_property(node, '', prop)
    roughness = MAT.create_material_expression(material, ue.MaterialExpressionConstant, -360, 750)
    roughness.set_editor_property('r', 0.82)
    assert MAT.connect_material_property(roughness, '', ue.MaterialProperty.MP_ROUGHNESS)
    MAT.recompile_material(material)
    save(material)
    return material


def fade_materials():
    path = ROOT + '/M_TreeDither'
    if not ue.EditorAssetLibrary.does_asset_exist(path):
        assert ue.EditorAssetLibrary.duplicate_asset('/Game/_Other/Model/CommonMaterial/M_Obj', path)
        material = ue.load_asset(path)
        material.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
        alpha = MAT.create_material_expression(material, ue.MaterialExpressionScalarParameter, -600, 400)
        alpha.set_editor_property('parameter_name', 'TreeFade')
        alpha.set_editor_property('default_value', 1.0)
        dither = MAT.create_material_expression(material, ue.MaterialExpressionMaterialFunctionCall, -300, 400)
        dither.set_material_function(ue.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
        names = MAT.get_material_expression_input_names(dither)
        print('DITHER_INPUTS', names)
        assert MAT.connect_material_expressions(alpha, '', dither, str(names[0]))
        assert MAT.connect_material_property(dither, '', ue.MaterialProperty.MP_OPACITY_MASK)
        MAT.recompile_material(material)
        save(material)
    material = ue.load_asset(path)
    result = []
    for suffix in ['104', '103', '122']:
        index = len(result) + 1
        source = '/Game/_Other/Model/materialinstance/MI_tree0' + str(index) + '_m_AT__' + suffix
        target = ROOT + '/MI_TreeDither' + str(index)
        if not ue.EditorAssetLibrary.does_asset_exist(target):
            assert ue.EditorAssetLibrary.duplicate_asset(source, target)
        instance = ue.load_asset(target)
        MAT.set_material_instance_parent(instance, material)
        MAT.set_material_instance_scalar_parameter_value(instance, 'TreeFade', 1.0)
        MAT.update_material_instance(instance)
        save(instance)
        result.append(instance)
    return result


def install_table(hit_effect, fell_effect, materials, mark_material):
    struct = ue.load_object(None, '/Script/Shoot.TreeChoppingRow')
    assert struct, 'Full ShootEditor build is required'
    path = ROOT + '/DT_TreeChopping'
    if ue.EditorAssetLibrary.does_asset_exist(path):
        table = ue.load_asset(path)
    else:
        factory = ue.DataTableFactory()
        factory.set_editor_property('struct', struct)
        table = TOOLS.create_asset('DT_TreeChopping', ROOT, ue.DataTable, factory)
        rows = []
        for species, material in zip('ABC', materials):
            rows.append({'Name': 'Tree' + species, 'HitsRequired': 3,
                         'Drops': [{'ItemClass': '/Game/_Demo/PCG/Chopping/BP_WoodLog.BP_WoodLog_C', 'Count': 3}],
                         'HitLeafEffect': hit_effect.get_path_name(), 'FellingEffect': fell_effect.get_path_name(),
                         'ShakeDuration': 0.45, 'ShakeAngle': 2.5, 'FallDuration': 1.4,
                         'FallenHoldDuration': 1.2, 'FadeDuration': 2.5,
                         'FadeMaterials': [material.get_path_name()]})
        assert ue.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows), struct)
        save(table)
    rows = json.loads(ue.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    for row in rows:
        row['ChopMarkMaterial'] = mark_material.get_path_name()
    assert ue.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows), struct)
    save(table)
    for species in 'ABC':
        blueprint = ue.load_asset(ROOT + '/BP_ChoppableTree' + species)
        defaults = ue.get_default_object(blueprint.generated_class())
        defaults.set_editor_property('ChoppingConfig', ue.DataTableRowHandle(data_table=table, row_name='Tree' + species))
        ue.BlueprintEditorLibrary.compile_blueprint(blueprint)
        save(blueprint)
    return table


def build():
    material = leaf_material()
    hit = leaf_system('NS_TreeHitLeaves', 12, material)
    fell = leaf_system('NS_TreeFellingLeaves', 40, material)
    fades = fade_materials()
    mark = chop_mark_material()
    table = install_table(hit, fell, fades, mark)
    return {'table': table.get_path_name(), 'chop_mark': mark.get_path_name(), 'effects': [hit.get_path_name(), fell.get_path_name()],
            'fade_materials': [material.get_path_name() for material in fades]}


result = build()
print('TREE_CHOPPING_ASSETS', result)
