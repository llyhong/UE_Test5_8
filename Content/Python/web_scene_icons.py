import unreal, json, pathlib, hashlib, base64
import web_scene_grid as sg
pending={}
def start():
    data=sg.registry();count=0
    for e in data['entries']:
        a=sg.find(e)
        if not a:continue
        path=e['assetPath']
        if 'instanceIndex' not in e:
            meshes=[c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh and c.is_visible() and not c.get_editor_property('hidden_in_game')]
            main=next((c for c in meshes if c.get_name()=='PlantMesh'),meshes[0] if meshes else None)
            if main and not main.static_mesh.get_path_name().startswith('/Engine/'):
                path=main.static_mesh.get_path_name().split('.')[0]
            elif e['class']=='BP_Tree_C':path='/Game/_Other/Model/model/Tree03__188'
        name='scene-'+hashlib.sha256(path.encode()).hexdigest()[:12]+'.png'
        e['icon']='icons/'+name
        if name not in pending:
            pending[name]=path
            count+=1
    sg.save(data)
    return {'requested':count,'assets':pending}
