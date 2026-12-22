"""Populate actor/model sources in the existing DT_FoodID ingredient table.

Run in Unreal Python after compiling FItemActorInfo.IngredientActorClass.
"""
import json
from pathlib import Path
import unreal

table_path = '/Game/_Demo/Data/Menu/DT_FoodID'
table = unreal.load_asset(table_path)
if not table:
    raise RuntimeError('Existing ingredient table is missing: ' + table_path)
rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
if not rows or 'IngredientActorClass' not in rows[0]:
    raise RuntimeError('Compile the IngredientActorClass property before updating ingredients')

backup = Path(unreal.Paths.project_saved_dir()) / 'SpawnerSelection' / 'DT_FoodID_before_selection.json'
backup.parent.mkdir(parents=True, exist_ok=True)
if not backup.exists():
    backup.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf-8')

names = ['BP_Tomato', 'BP_Yumi', 'BP_Egg', 'BP_Beef', 'BP_RawMushroom',
         'BP_Mushroom', 'BP_Lettuce', 'BP_Luolei', 'BP_Apple', 'BP_ForestCap']
actor_by_id = {}
for name in names:
    actor_class = unreal.EditorAssetLibrary.load_blueprint_class('/Game/_Demo/Blueprints/Pickable/' + name)
    if not actor_class:
        raise RuntimeError('Missing ingredient blueprint: ' + name)
    default = unreal.get_default_object(actor_class)
    item_id = default.get_item_id()
    mesh = default.get_editor_property('ItemMesh').get_editor_property('static_mesh')
    if item_id < 0 or not mesh or item_id in actor_by_id:
        raise RuntimeError('Ingredient blueprint has no unique valid item/model: ' + name)
    actor_by_id[item_id] = actor_class.get_path_name()

for row in rows:
    item_id = int(row['Name']) if row['Name'].isnumeric() else int(row['ItemID'])
    if item_id in actor_by_id:
        row['IngredientActorClass'] = actor_by_id[item_id]

if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows, ensure_ascii=False)):
    raise RuntimeError('Could not update the existing ingredient table')
if not unreal.EditorAssetLibrary.save_loaded_asset(table, False):
    raise RuntimeError('Could not save the ingredient table')

result = {'table': table_path, 'configured_ingredients': actor_by_id, 'row_count': len(rows)}
report = backup.parent / 'ingredient_configuration.json'
report.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
unreal.log(json.dumps(result, ensure_ascii=False))
