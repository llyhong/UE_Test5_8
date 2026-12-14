"""Unreal-side operations. Called only by the loopback placement web server."""
import json
import math
import pathlib
import sys
import unreal
import importlib

ROOT=pathlib.Path(unreal.Paths.project_dir()).resolve()
MODULE=str(ROOT/'Tools/placement-web')
if MODULE not in sys.path:sys.path.insert(0,MODULE)
import placement_core as core
import grid_core as grid
import web_scene_grid
importlib.reload(core)
importlib.reload(web_scene_grid)

TAG='WebPlacementMapV1'
ID_PREFIX='WebPlacementId:'
RESOURCE_PREFIX='WebPlacementResource:'

def world():
    if unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).is_in_play_in_editor():raise ValueError('请先退出运行/模拟模式再摆放餐桌、设备或资源')
    w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if w is None or w.get_path_name().split('.')[0]!=core.LEVEL:raise ValueError('请先在虚幻编辑器打开 Kitchen_New 关卡')
    return w

def actors():return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def vec(v):return [float(v.x),float(v.y),float(v.z)]
def tags(a):return [str(t) for t in a.tags]
def managed():
    result={}
    for a in actors().get_all_level_actors():
        ts=tags(a)
        if TAG not in ts:continue
        ids=[t[len(ID_PREFIX):] for t in ts if t.startswith(ID_PREFIX)]
        if len(ids)!=1 or ids[0] in result:raise ValueError('场景中存在重复点位 ID，请先处理复制的标记物件')
        result[ids[0]]=a
    return result

def terrain_hit(pixel):
    w=world();start,end=core.ray(pixel['x'],pixel['y'])
    # Only Landscape is the calibrated map surface. Trees, props and editor volumes
    # must not make a resource land on another resource or a trigger box.
    ignore=[a for a in actors().get_all_level_actors() if not isinstance(a,unreal.LandscapeProxy)]
    hit=unreal.SystemLibrary.line_trace_single(w,unreal.Vector(*start),unreal.Vector(*end),
          unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,True,ignore,unreal.DrawDebugTrace.NONE)
    if hit is None:raise ValueError('此处没有可投放的地形，请在地图地面上选择位置')
    info=hit.to_dict()
    if not info['blocking_hit'] or not isinstance(info['hit_actor'],unreal.LandscapeProxy):raise ValueError('没有命中当前地形')
    normal=vec(info['impact_normal'])
    if normal[2]<.35:raise ValueError('此处坡度过陡，请选择更平缓的地面')
    return vec(info['impact_point']),normal

def mesh_and_default(resource):
    mesh=unreal.load_asset(resource.get('previewMesh',resource['assetPath']))
    if not isinstance(mesh,unreal.StaticMesh):raise ValueError('缺少静态网格资源：'+resource['name'])
    box=mesh.get_bounding_box();size=vec(box.max-box.min)
    if resource['kind']=='blueprint':scale=[1.,1.,1.]
    else:
        longest=max(size)
        if longest<=0:raise ValueError('资源尺寸无效')
        value=resource['targetSizeCm']/longest;scale=[value]*3
    return mesh,float(box.min.z),scale

def resolve(payload):
    resource=core.catalog()[payload['resourceKey']]
    yaw=round(core.number(payload.get('yaw',0),-360,360)/90)*90
    if core.free(payload) and payload.get('pixel'):
        xy=grid.unproject(payload['pixel'])
        g=core.free_grid(*xy)
    elif payload.get('grid'):
        g=grid.validate(payload['grid'],resource['footprint'],yaw)
        xy=grid.center(g)
    else:
        xy=grid.unproject(payload['pixel']);g=grid.snap(*xy,resource['footprint'],yaw)
        grid.validate(g,resource['footprint'],yaw)
        xy=grid.center(g)
    surface,normal=terrain_hit(core.project(xy))
    if core.free(payload):surface[:2]=xy
    mesh,minz,default=mesh_and_default(resource)
    scale=default
    if not isinstance(scale,list) or len(scale)!=3:raise ValueError('缩放值无效')
    scale=[core.number(v,.001,100) for v in scale]
    offset=core.number(payload.get('heightOffset',0),-2000,2000)
    box=mesh.get_bounding_box();cx=(box.min.x+box.max.x)*.5*scale[0];cy=(box.min.y+box.max.y)*.5*scale[1]
    if resource['category']=='T':cx=cy=0.
    angle=math.radians(yaw);dx=cx*math.cos(angle)-cy*math.sin(angle);dy=cx*math.sin(angle)+cy*math.cos(angle)
    location=[surface[0]-dx,surface[1]-dy,surface[2]-minz*scale[2]+offset]
    return {'resourceKey':resource['key'],'assetPath':resource['assetPath'],'kind':resource['kind'],
      'transform':{'location':location,'rotation':[0.,yaw,0.],'scale':scale},'surfaceLocation':surface,
      'pixel':core.project(surface),'surfaceNormal':normal,'heightOffset':offset,'grid':g,'footprint':resource['footprint'],
      'plantRow':resource.get('plantRow'),'plantTable':resource.get('plantTable')}

def actor_data(a):
    rotation=a.get_actor_rotation()
    return {'actorPath':a.get_path_name(),'label':a.get_actor_label(),
      'transform':{'location':vec(a.get_actor_location()),'rotation':[rotation.pitch,rotation.yaw,rotation.roll],'scale':vec(a.get_actor_scale3d())}}

def snapshot(payload):
    w=world();existing=[]
    for a in actors().get_all_level_actors():
        if TAG in tags(a) or a.get_class().get_name()!='BP_Tree_C':continue
        row=a.get_editor_property('plant_info_row')
        if str(row.row_name)!='apple_tree':continue
        item=actor_data(a);item.update({'resourceKey':'apple_tree','name':'现有苹果树','pixel':core.project(item['transform']['location']),
          'readOnly':True,'meshVisible':any(c.static_mesh is not None for c in a.get_components_by_class(unreal.StaticMeshComponent))})
        existing.append(item)
    current={pid:{**actor_data(a),'resourceKey':next((t[len(RESOURCE_PREFIX):] for t in tags(a) if t.startswith(RESOURCE_PREFIX)),None)} for pid,a in managed().items()}
    if web_scene_grid.REGISTRY.exists():existing=web_scene_grid.snapshot()
    return {'level':core.LEVEL,'existing':existing,'managed':current,'connected':True}

def managed_shape(actor,i,j,w,h):
    xy=next((tag[7:] for tag in tags(actor) if tag.startswith('FreeXY=')),None)
    if xy:
        return {'resourceKey':'mushroom','surfaceLocation':list(map(float,xy.split(',')))}
    return {'grid':dict(i=i,j=j,w=w,h=h)}

def apply_one(point):
    point=core.validate_point(point);resource=core.catalog()[point['resourceKey']]
    canonical=resolve({'resourceKey':point['resourceKey'],'grid':point['grid'],'pixel':point['pixel'],'yaw':point['transform']['rotation'][1],'heightOffset':point.get('heightOffset',0)})
    if any(abs(point['transform'][k][i]-canonical['transform'][k][i])>.05 for k in ['location','rotation','scale'] for i in range(3)):raise ValueError('变换与固定占格不一致；请在网页重新应用该点位')
    for e in web_scene_grid.snapshot():
        if e['group'] not in ['ground','stacked'] and core.conflict(point,{'grid':e['grid']}):raise ValueError('位置被原场景物件占用：'+e['name'])
    for pid,a in managed().items():
        if pid==point['id']:continue
        gtag=next((t for t in tags(a) if t.startswith('GridCell=')),None)
        stag=next((t for t in tags(a) if t.startswith('GridSize=')),None)
        if gtag and stag:
            i,j=map(int,gtag.split('=')[1].split(','));w,h=map(int,stag.split('=')[1].split('x'))
            if core.conflict(point,managed_shape(a,i,j,w,h)):raise ValueError('位置被已投放资源占用：'+pid)
    original=managed().get(point['id']);new_actor=None
    resource_tag=RESOURCE_PREFIX+point['resourceKey']
    old_transform=original.get_actor_transform() if original else None
    replace=original is not None and resource_tag not in tags(original)
    t=point['transform'];position=unreal.Vector(*t['location']);rotation=unreal.Rotator(pitch=t['rotation'][0],yaw=t['rotation'][1],roll=t['rotation'][2])
    if not unreal.EditorAssetLibrary.does_asset_exist(resource['assetPath']):raise ValueError('资源不存在')
    try:
        with unreal.ScopedEditorTransaction('Web placement '+point['id']):
            a=original if original and not replace else None
            if a is None:
                if resource['kind']=='blueprint':
                    cls=unreal.load_class(None,resource['assetPath']+'.'+resource['assetPath'].rsplit('/',1)[1]+'_C')
                    if cls is None:raise ValueError('蓝图类无法加载')
                    a=actors().spawn_actor_from_class(cls,position,rotation,transient=False)
                else:
                    a=actors().spawn_actor_from_object(unreal.load_asset(resource['assetPath']),position,rotation,transient=False)
                if a is None:raise RuntimeError('场景创建失败')
                new_actor=a
            a.modify()
            a.set_actor_location_and_rotation(position,rotation,False,True)
            a.set_actor_scale3d(unreal.Vector(*t['scale']))
            if point['resourceKey']=='apple_tree':
                a.set_editor_property('plant_info_row',unreal.DataTableRowHandle(data_table=unreal.load_asset(resource['plantTable']),row_name=resource['plantRow']))
                mesh=unreal.load_asset(resource['previewMesh'])
                for component in a.get_components_by_class(unreal.StaticMeshComponent):
                    if component.get_name()=='PlantMesh':component.set_static_mesh(mesh)
                a.set_editor_property('plant_key_override','web_'+point['id'])
            a.set_actor_label('WEB_'+point['number']+'_'+point['name'])
            a.set_folder_path('WebPlacements/'+point['category'])
            g=point['grid']
            placement_tags=['FreeXY=%.8f,%.8f'%tuple(point['surfaceLocation'][:2])] if core.free(point) else ['GridPlaceable']
            a.set_editor_property('tags',[TAG,ID_PREFIX+point['id'],resource_tag,*placement_tags,'GridCell=%d,%d'%(g['i'],g['j']),'GridSize=%dx%d'%(g['w'],g['h']),'GridCellSize=150','GridOrigin=0,0'])
            if replace and not actors().destroy_actor(original):raise RuntimeError('原资源替换失败')
            actual=actor_data(a)
        return {'id':point['id'],'ok':True,**actual}
    except Exception:
        if new_actor:actors().destroy_actor(new_actor)
        elif original and old_transform:original.set_actor_transform(old_transform,False,True)
        raise

def apply(payload):
    world();points=core.validate_document(payload)
    if any(p.get('readOnly') for p in points):raise ValueError('已有场景物件不能通过新增点位接口修改')
    results=[]
    for p in points:
        try:results.append(apply_one(p))
        except Exception as error:results.append({'id':p['id'],'ok':False,'error':str(error)})
    unreal.EditorLevelLibrary.editor_invalidate_viewports()
    return {'results':results,'level':core.LEVEL,'saved':False}

def apply_all(payload):
    world();points=core.validate_document(payload)
    requested=payload.get('existing')
    if not isinstance(requested,list) or len(requested)>5000:
        raise ValueError('原场景目标必须为 0–5000 项')
    ids=set()
    for item in requested:
        if not isinstance(item,dict) or set(item)!={'id','grid'}:
            raise ValueError('原场景目标只允许 ID 和格子坐标')
        pid=item['id']
        if not isinstance(pid,str) or not 1<=len(pid)<=64 or pid in ids:
            raise ValueError('原场景目标 ID 无效或重复')
        ids.add(pid)
    scene=web_scene_grid.snapshot();byid={e['id']:e for e in scene}
    if len(byid)!=len(scene):raise ValueError('原场景登记存在重复 ID')
    targets=[];existing_errors={};point_errors={}
    for item in requested:
        pid=item['id'];entry=byid.get(pid)
        try:
            if entry is None or not entry.get('movable'):raise ValueError('未找到可移动的原场景物件，请刷新场景')
            g=grid.validate(item['grid'],entry['footprint'],0)
            if g!=entry['grid']:raise ValueError('原场景物件所在格子已改变，请刷新场景后重试')
            targets.append(entry)
        except Exception as error:existing_errors[pid]=str(error)
    shapes=[]
    for pid,a in managed().items():
        ts=tags(a);gtag=next((t for t in ts if t.startswith('GridCell=')),None);stag=next((t for t in ts if t.startswith('GridSize=')),None)
        if gtag and stag:
            i,j=map(int,gtag.split('=')[1].split(','));w,h=map(int,stag.split('=')[1].split('x'))
            shapes.append((pid,managed_shape(a,i,j,w,h)))
    for p in points:
        for e in scene:
            if e['group'] not in ('ground','stacked') and core.conflict(p,{'grid':e['grid']}):
                point_errors.setdefault(p['id'],'位置被原场景物件占用：'+e['name'])
        for pid,shape in shapes:
            if pid!=p['id'] and core.conflict(p,shape):
                point_errors.setdefault(p['id'],'位置被已投放资源占用：'+pid)
    for entry in targets:
        if entry.get('aligned') or entry['group'] in ('ground','stacked'):continue
        shape={'grid':entry['grid']}
        for other in scene:
            if other['id']!=entry['id'] and other['group'] not in ('ground','stacked') and core.conflict(shape,{'grid':other['grid']}):
                existing_errors.setdefault(entry['id'],'目标格子被 '+other['name']+' 占用')
        for p in points:
            if core.conflict(shape,p):existing_errors.setdefault(entry['id'],'目标格子已有投放点：'+p['number'])
        for pid,other in shapes:
            if core.conflict(shape,other):existing_errors.setdefault(entry['id'],'目标格子被已投放资源占用：'+pid)
    if existing_errors or point_errors:
        error='批量预检失败，本次未写入虚幻；请刷新场景并处理占格冲突'
        existing_results=[]
        for item in requested:
            pid=item['id'];entry=byid.get(pid)
            skipped=pid not in existing_errors and entry is not None and bool(entry.get('aligned'))
            existing_results.append({'id':pid,'ok':skipped,'skipped':skipped,**({} if skipped else {'error':existing_errors.get(pid,error)})})
        return {'results':[{'id':p['id'],'ok':False,'error':point_errors.get(p['id'],error)} for p in points],
                'existingResults':existing_results,'level':core.LEVEL,'saved':False,'aborted':True}
    existing_results=[];results=[]
    with unreal.ScopedEditorTransaction('Apply all web placements and align existing resources'):
        for entry in targets:
            pid=entry['id']
            if entry.get('aligned'):
                existing_results.append({'id':pid,'ok':True,'skipped':True});continue
            try:
                web_scene_grid.move({'id':pid,'grid':dict(entry['grid'])})
                existing_results.append({'id':pid,'ok':True,'skipped':False})
            except Exception as error:
                existing_results.append({'id':pid,'ok':False,'error':str(error),'skipped':False})
        for p in points:
            try:
                canonical=resolve({'resourceKey':p['resourceKey'],'grid':p['grid'],'pixel':p['pixel'],
                                   'yaw':p['transform']['rotation'][1],'heightOffset':p.get('heightOffset',0)})
                point={**p,**canonical}
                actual=apply_one(point)
                if actual['ok']:
                    point.update({'actorPath':actual['actorPath'],'transform':actual['transform']})
                    point.pop('error',None)
                    actual={**actual,'point':point}
                results.append(actual)
            except Exception as error:results.append({'id':p['id'],'ok':False,'error':str(error)})
    unreal.EditorLevelLibrary.editor_invalidate_viewports()
    return {'results':results,'existingResults':existing_results,'level':core.LEVEL,'saved':False}

def delete(payload):
    world();pid=str(payload['id']);a=managed().get(pid)
    if a:
        with unreal.ScopedEditorTransaction('Delete web placement '+pid):
            if not actors().destroy_actor(a):raise RuntimeError('删除失败')
    return {'id':pid,'deleted':True}

def focus(payload):
    world();a=managed().get(payload.get('id'))
    if not a and payload.get('actorPath'):
        a=next((a for a in actors().get_all_level_actors() if a.get_path_name()==payload['actorPath']),None)
    if a is None:raise ValueError('该点位尚未应用到场景')
    actors().set_selected_level_actors([a])
    loc=a.get_actor_location()
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(loc+unreal.Vector(-1200,-1200,850),unreal.Rotator(pitch=-24,yaw=45,roll=0))
    return {'focused':a.get_path_name()}

def save_level(payload):
    world()
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level():raise RuntimeError('关卡保存失败')
    return {'saved':True,'level':core.LEVEL}

def dispatch(operation,payload):
    if operation=='move_existing':
        world()
        for a in managed().values():
            ts=tags(a);gtag=next((t for t in ts if t.startswith('GridCell=')),None);stag=next((t for t in ts if t.startswith('GridSize=')),None)
            if gtag and stag:
                i,j=map(int,gtag.split('=')[1].split(','));w,h=map(int,stag.split('=')[1].split('x'))
                if core.conflict({'grid':payload['grid']},managed_shape(a,i,j,w,h)):raise ValueError('目标格子被已投放资源占用')
        return web_scene_grid.move(payload)
    handlers={'snapshot':snapshot,'resolve':resolve,'resolve_many':lambda p:[resolve(v) for v in p['points']], 'apply':apply,'apply_all':apply_all,'delete':delete,'focus':focus,'save_level':save_level}
    if operation not in handlers:raise ValueError('未知操作')
    return handlers[operation](payload)
