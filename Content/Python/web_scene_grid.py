"""Snap existing scene resources without replacing their gameplay actors."""
import hashlib, json, math, pathlib, sys, datetime, unreal
ROOT=pathlib.Path(unreal.Paths.project_dir()).resolve()
if str(ROOT/'Tools/placement-web') not in sys.path:sys.path.insert(0,str(ROOT/'Tools/placement-web'))
import grid_core as grid
import importlib
importlib.reload(grid)
REGISTRY=ROOT/'Saved/PlacementWeb/scene-grid.json'
def eas():return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def v(p):return [p.x,p.y,p.z]
def transform(t):
    r=t.rotation.rotator()
    return {'location':v(t.translation),'rotation':[r.pitch,r.yaw,r.roll],'scale':v(t.scale3d)}
def identify(path):return 'scene-'+hashlib.sha256(path.encode()).hexdigest()[:16]
def registry():return json.loads(REGISTRY.read_text(encoding='utf-8')) if REGISTRY.exists() else {'entries':[]}
def save(data):REGISTRY.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
def bounds(a):
    parts=[]
    for c in a.get_components_by_class(unreal.StaticMeshComponent)+a.get_components_by_class(unreal.SkeletalMeshComponent):
        if not c.is_visible() or c.get_editor_property('hidden_in_game') or c.get_name().endswith('_Debug'):continue
        if isinstance(c,unreal.StaticMeshComponent) and not c.static_mesh:continue
        o,e,_=unreal.SystemLibrary.get_component_bounds(c)
        if max(e.x,e.y,e.z)>10000:continue
        parts.append((o,e))
    if not parts:
        loc=a.get_actor_location();return [loc.x,loc.y,loc.z],[100,100,100]
    lo=[min(getattr(o,k)-getattr(e,k) for o,e in parts) for k in ['x','y','z']]
    hi=[max(getattr(o,k)+getattr(e,k) for o,e in parts) for k in ['x','y','z']]
    return [(l+h)/2 for l,h in zip(lo,hi)],[h-l for l,h in zip(lo,hi)]
def find(entry):
    return next((a for a in eas().get_all_level_actors() if a.get_path_name()==entry['actorPath']),None)
def get_t(entry,a):
    if 'instanceIndex' in entry:
        c=next(c for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent) if c.get_name()==entry['component'])
        return c.get_instance_transform(entry['instanceIndex'],world_space=True),c
    return a.get_actor_transform(),None
def set_t(entry,a,t):
    _,c=get_t(entry,a)
    a.modify()
    if c:
        c.modify()
        if not c.update_instance_transform(entry['instanceIndex'],t,world_space=True,mark_render_state_dirty=True,teleport=True):raise RuntimeError('Foliage update failed')
    elif not a.set_actor_transform(t,False,True):raise RuntimeError('Actor move failed')
def tag(a,g,group):
    old=[str(t) for t in a.tags if not str(t).startswith(('GridCell=','GridSize=','GridOrigin=','GridCellSize=')) and str(t) not in ['GridPlaceable','GridGround','GridStacked']]
    a.set_editor_property('tags',old+['GridGround' if group=='ground' else 'GridPlaceable','GridCell=%d,%d'%(g['i'],g['j']),'GridSize=%dx%d'%(g['w'],g['h']),'GridCellSize=150','GridOrigin=0,0'])
def build_plan():
    entries=[]
    for a in eas().get_all_level_actors():
        name=a.get_class().get_name();ts=[str(t) for t in a.tags]
        if 'WebPlacementMapV1' in ts:continue
        if isinstance(a,unreal.InstancedFoliageActor):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                if not c.static_mesh:continue
                mesh=c.static_mesh;box=mesh.get_bounding_box()
                for n in range(c.get_instance_count()):
                    t=c.get_instance_transform(n,world_space=True);loc=v(t.translation)
                    # Logical planting footprint excludes the overhanging canopy.
                    fp=[1,1] if 'bush' in mesh.get_name() else [2,2]
                    path=a.get_path_name()+':'+c.get_name()+':'+str(n)
                    entries.append({'id':identify(path),'actorPath':a.get_path_name(),'component':c.get_name(),'instanceIndex':n,'name':mesh.get_name()+' '+str(n+1),'assetPath':mesh.get_path_name().split('.')[0],'class':name,'footprint':fp,'group':'resource','centerOffset':[0,0],'old':transform(t),'tags':[],'resourceKey':'tree' if 'bush' not in mesh.get_name() else 'bush','typeKey':mesh.get_path_name()})
            continue
        cs=a.get_components_by_class(unreal.StaticMeshComponent)
        if name!='BP_Tree_C' and not cs:continue
        if name in ['BP_StylizedSkyShoot_C','BP_WeatherSystem_C'] or isinstance(a,unreal.LandscapeProxy):continue
        if not (name.startswith('BP_') or name=='StaticMeshActor'):continue
        center,dims=bounds(a);t=transform(a.get_actor_transform());loc=t['location']
        meshes=[c.static_mesh for c in cs if c.static_mesh and c.is_visible() and not c.get_editor_property('hidden_in_game')]
        asset=a.get_class().get_path_name().split('.')[0] if name.startswith('BP_') else (meshes[0].get_path_name().split('.')[0] if meshes else '')
        key=name+(':'+meshes[0].get_path_name() if meshes else '')
        fp=[max(1,math.ceil(d/grid.CELL-1e-4)) for d in dims[:2]]
        group='resource';rkey='crate'
        if name in ['BP_TomatoTree_C','BP_YumiTree_C','BP_LettuceTree_C']:fp=[1,1];center=loc[:];rkey={'BP_TomatoTree_C':'carrot','BP_YumiTree_C':'wheat','BP_LettuceTree_C':'bush'}[name]
        if name=='BP_Tree_C':fp=[2,2];center=loc[:];rkey='apple_tree';key=name
        if name=='BP_Chair_C':fp=[2,2]
        if name=='BP_Chicken_C':fp=[1,1];center=loc[:]
        if name in ['BP_DailyMenuWall_C','BP_OutdoorBasket_C','BP_Juicer_C']:group='stacked'
        if name=='StaticMeshActor' and ('Plane'==a.get_actor_label() or 'Shelter' in a.get_actor_label()):group='ground'
        if name=='StaticMeshActor' and 'wall' in a.get_actor_label().lower():group='edge'
        # Footprints follow current orientation for original actors. Reposition
        # only: rotations/scale and composite component relationships are preserved.
        entries.append({'id':identify(a.get_path_name()),'actorPath':a.get_path_name(),'name':a.get_actor_label(),'assetPath':asset,'class':name,'footprint':fp,'group':group,'centerOffset':[center[k]-loc[k] for k in range(2)],'old':t,'tags':[str(t) for t in a.tags],'resourceKey':rkey,'typeKey':key})
    # Freeze identical resource types to the same footprint, even if bounds vary.
    sizes={}
    for e in entries:
        sizes[e['typeKey']]=[max(sizes.get(e['typeKey'],[1,1])[k],e['footprint'][k]) for k in range(2)]
    occupied=set()
    for e in sorted(entries,key=lambda e:({'edge':0,'resource':1,'ground':2,'stacked':3}[e['group']],-e['footprint'][0]*e['footprint'][1],e['id'])):
        e['footprint']=sizes[e['typeKey']]
        loc=e['old']['location'];xy=[loc[k]+e['centerOffset'][k] for k in range(2)]
        g=grid.snap(*xy,e['footprint'])
        if e['group'] not in ['ground','stacked']:
            g=grid.nearest_free(g,occupied);occupied|=grid.cells(g)
        e['grid']=g;cx,cy=grid.center(g)
        e['new']={**e['old'],'location':[cx-e['centerOffset'][0],cy-e['centerOffset'][1],loc[2]]}
        e['moveCm']=math.hypot(e['new']['location'][0]-loc[0],e['new']['location'][1]-loc[1])
    return {'version':1,'grid':grid.GRID,'entries':entries,'created':datetime.datetime.now().isoformat()}
def apply_plan(data):
    backup=ROOT/'Saved/PlacementWeb/backups'/datetime.datetime.now().strftime('grid-%Y%m%d-%H%M%S')
    backup.mkdir(parents=True,exist_ok=True)
    (backup/'before.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
    changed=[]
    try:
        with unreal.ScopedEditorTransaction('Align scene resources to 150cm grid'):
            for e in data['entries']:
                a=find(e)
                if a is None:raise RuntimeError('Actor missing: '+e['name'])
                t,_=get_t(e,a);old,_=get_t(e,a);t.translation=unreal.Vector(*e['new']['location'])
                set_t(e,a,t);changed.append((e,a,old))
                if 'instanceIndex' not in e:tag(a,e['grid'],e['group'])
        data['backup']=str(backup);save(data)
    except:
        for e,a,t in reversed(changed):
            set_t(e,a,t)
            if 'instanceIndex' not in e:a.set_editor_property('tags',e['tags'])
        raise
    unreal.EditorLevelLibrary.editor_invalidate_viewports()
    return {'count':len(changed),'backup':str(backup),'maxMoveCm':max(e['moveCm'] for e in data['entries'])}
def facility_type(a):
    if isinstance(a,unreal.ChairSeat):return 'dining_table'
    if isinstance(a,unreal.CookingMachine):return 'cooking_machine'
    return None
def scene_entries():
    data=registry();known={e['actorPath'] for e in data['entries']}
    for a in eas().get_all_level_actors():
        kind=facility_type(a)
        if not kind or a.get_path_name() in known or 'WebPlacementMapV1' in [str(t) for t in a.tags]:continue
        center,dims=bounds(a);t=transform(a.get_actor_transform());loc=t['location']
        fp=[2,2] if kind=='dining_table' else [max(1,math.ceil(d/grid.CELL-1e-4)) for d in dims[:2]]
        g=grid.snap(*center[:2],fp)
        data['entries'].append({'id':identify(a.get_path_name()),'actorPath':a.get_path_name(),'name':a.get_actor_label(),
            'assetPath':a.get_class().get_path_name().split('.')[0],'class':a.get_class().get_name(),
            'footprint':fp,'group':'resource','centerOffset':[center[k]-loc[k] for k in range(2)],
            'old':t,'tags':[str(t) for t in a.tags],'resourceKey':'crate','grid':g,'typeKey':a.get_class().get_path_name()})
    return data
def snapshot():
    out=[]
    for e in scene_entries()['entries']:
        a=find(e)
        if a is None:continue
        t,_=get_t(e,a);actual=transform(t);loc=actual['location'];center=[loc[k]+e['centerOffset'][k] for k in range(2)]
        g=grid.snap(*center,e['footprint']);aligned=all(abs(center[k]-grid.center(g)[k])<.01 for k in range(2))
        mesh_visible=any(c.static_mesh for c in a.get_components_by_class(unreal.StaticMeshComponent))
        kind=facility_type(a);label=a.get_actor_label()
        category='K' if kind else 'T' if e['resourceKey'] in ['tree','apple_tree','bush'] else 'C' if 'Tree_C' in e['class'] else 'R'
        display=('餐桌 / ' if kind=='dining_table' else 'CookingMachine / ')+label if kind else e['name']
        out.append({**e,'tags':[str(t) for t in a.tags],'name':display,'sourceName':label,'facilityType':kind,'transform':actual,'grid':g,'aligned':aligned,'pixel':grid.project(center),'readOnly':True,'movable':True,'meshVisible':mesh_visible,'number':'S'+str(len(out)+1).zfill(2),'category':category})
    return out
def move(payload):
    data=scene_entries();entry=next((e for e in data['entries'] if e['id']==payload.get('id')),None)
    if not entry:raise ValueError('未找到原场景物件')
    g=payload.get('grid');grid.validate(g,entry['footprint'],0)
    for other in snapshot():
        if other['id']!=entry['id'] and other['group'] not in ['ground','stacked'] and entry['group'] not in ['ground','stacked'] and grid.cells(g)&grid.cells(other['grid']):raise ValueError('目标格子被 '+other['name']+' 占用')
    a=find(entry);t,_=get_t(entry,a);xy=grid.center(g)
    with unreal.ScopedEditorTransaction('Move existing grid resource'):
        t.translation=unreal.Vector(xy[0]-entry['centerOffset'][0],xy[1]-entry['centerOffset'][1],t.translation.z)
        set_t(entry,a,t)
        if 'instanceIndex' not in entry:tag(a,g,entry['group'])
    entry['grid']=g;save(data)
    return {'moved':entry['id']}
def restore(path):
    data=json.loads(pathlib.Path(path).read_text(encoding='utf-8'))
    with unreal.ScopedEditorTransaction('Restore resource positions before grid alignment'):
        for e in data['entries']:
            a=find(e)
            if not a:continue
            r=e['old']['rotation'];t=unreal.Transform(location=unreal.Vector(*e['old']['location']),rotation=unreal.Rotator(pitch=r[0],yaw=r[1],roll=r[2]),scale=unreal.Vector(*e['old']['scale']))
            set_t(e,a,t)
            if 'instanceIndex' not in e:a.set_editor_property('tags',e['tags'])
    return {'restored':len(data['entries'])}
