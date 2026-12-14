"""Terrain exports use actual Landscape paint weights, not historical source masks."""
import json, pathlib, unreal
import sys

ROOT=pathlib.Path(unreal.Paths.project_dir()).resolve()
if str(ROOT/'Tools/placement-web') not in sys.path:sys.path.insert(0,str(ROOT/'Tools/placement-web'))
import grid_core as grid
OUT=ROOT/'Saved/GameUIGallery/placements/terrain-data'
LAYERS=['sand_01_test','sand02_path','sea_sand','soil_01','ground_grass_02','ground_grass_01','sand03_pebbles','soil_02']

def landscape():
    world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world.get_path_name().split('.')[0]!='/Game/_BLOCKOUT/Kitchen_New':raise ValueError('Open Kitchen_New first')
    return next(a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if isinstance(a,unreal.Landscape))

def export_asset(asset,path):
    task=unreal.AssetExportTask();task.object=asset;task.filename=str(path);task.automated=True;task.prompt=False;task.replace_identical=True
    task.exporter=unreal.TextureExporterPNG()
    if not unreal.Exporter.run_asset_export_task(task):raise RuntimeError('Texture export failed: '+str(path))

def export_weights():
    land=landscape();OUT.mkdir(parents=True,exist_ok=True)
    # Native landscape vertices: 253 x 316, 100 cm apart. Render pixel centres
    # on vertices, with half a vertex interval beyond the physical boundary.
    box=unreal.Box2D(min=unreal.Vector2D(-12800,-12800),max=unreal.Vector2D(12500,18800))
    results=[]
    for pack in range(2):
        rt=unreal.RenderingLibrary.create_render_target2d(land,253,316,unreal.TextureRenderTargetFormat.RTF_RGBA8,unreal.LinearColor(0,0,0,0))
        rt.set_editor_property('target_gamma',1.0)
        if not land.render_weightmaps(unreal.Transform(),box,LAYERS[pack*4:pack*4+4],rt):raise RuntimeError('Weight export failed')
        unreal.RenderingLibrary.export_render_target(land,rt,str(OUT),'splat%d.png'%pack)
        results.append('splat%d.png'%pack)
    return results

def export_all():
    land=landscape();OUT.mkdir(parents=True,exist_ok=True)
    mat=unreal.load_asset('/Game/_Other/M_LandScapeNew')
    instance=land.get_editor_property('landscape_material')
    layers=[]
    for i,name in enumerate(LAYERS):
        node=unreal.find_object(None,mat.get_path_name()+':MaterialExpressionTextureSample_'+str(i+12))
        tex=node.get_editor_property('texture')
        export_asset(tex,OUT/('albedo%d.png'%i))
        layers.append({'index':i,'name':name,'splat':i//4,'channel':'RGBA'[i%4],'assetPath':tex.get_path_name().split('.')[0],
                       'albedo':'terrain-data/albedo%d.png'%i,'tiling':unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(instance,name+'_Tiling')})
    for i in range(2):export_asset(unreal.load_asset('/Game/_Other/Texture/Landscape/splat%d_control'%i),OUT/('source-splat%d.png'%i))
    export_weights()
    data={'version':1,'level':'/Game/_BLOCKOUT/Kitchen_New','material':instance.get_path_name(),'layers':layers,
      'bounds':{'minX':-12750,'minY':-12750,'maxX':12450,'maxY':18750},
      'canvas':{'minX':-15900,'minY':-12750,'sizeCm':31500,'pixels':1260},
      'grid':grid.GRID,
      'weights':{'width':253,'height':316,'origin':[-12750,-12750],'spacingCm':100,'axes':'image right = +X; image down = +Y','sampling':'vertices','files':['terrain-data/splat0.png','terrain-data/splat1.png'],'source':'current Landscape painted layers'},
      'sourceMasks':{'files':['terrain-data/source-splat0.png','terrain-data/source-splat1.png'],'note':'Historical 2048 x 2048 source textures; current material uses LandscapeLayerBlend, not these textures directly.'},
      'albedoMapping':{'type':'LandscapeLayerCoords','scale':25500,'rotation':0,'pan':[0,0]}}
    (OUT/'manifest.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
    return data

def capture():
    land=landscape();eas=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a=eas.spawn_actor_from_class(unreal.SceneCapture2D,unreal.Vector(-150,3000,30000),unreal.Rotator(pitch=-90,yaw=-90,roll=0),transient=True)
    try:
        c=a.get_component_by_class(unreal.SceneCaptureComponent2D)
        rt=unreal.RenderingLibrary.create_render_target2d(land,1260,1260,unreal.TextureRenderTargetFormat.RTF_RGBA8)
        c.set_editor_property('texture_target',rt);c.set_editor_property('projection_type',unreal.CameraProjectionMode.ORTHOGRAPHIC)
        c.set_editor_property('ortho_width',31500.0);c.set_editor_property('capture_source',unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        c.set_editor_property('capture_every_frame',False);c.set_editor_property('capture_on_movement',False)
        c.capture_scene()
        unreal.RenderingLibrary.export_render_target(land,rt,str(OUT),'overview.png')
    finally:eas.destroy_actor(a)
    return {'image':'terrain-data/overview.png'}
