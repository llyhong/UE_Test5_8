# 交互物件与食材

C++ `AItemActor` 提供通用的物品与悬停交互。食材蓝图提供实际的网格、碰撞和物品行引用。食材箱的食材选择流程从食材表读取食材行及其蓝图类，校验类能否加载、物品 ID 是否一致，并检查解锁与库存。

| 入口 | 位置与职责 |
| --- | --- |
| `AItemActor` | [ItemActor.h](../../Source/Shoot/Public/Item/ItemActor.h) 定义物品和行引用，[ItemActor.cpp](../../Source/Shoot/Private/Item/ItemActor.cpp) 读取 `ItemInfoRow` 以获取物品 ID、图标等。 |
| `AFoodSpawner` | [FoodSpawnerSelection.cpp](../../Source/Shoot/Private/Item/FoodSpawnerSelection.cpp) 用食材表生成可选项，并为选中的食材设置生成类和刷新显示。 |
| `DT_FoodID` | `/Game/_Demo/Data/Menu/DT_FoodID`，行结构为 [FItemActorInfo](../../Source/Shoot/Public/Data/ItemActorInfo.h)。 |
| `BP_Tomato` | `/Game/_Demo/Blueprints/Pickable/BP_Tomato`，继承 C++ `AItemActor`。蓝图的 `ItemInfoRow` 指向 `DT_FoodID` 的 `0` 行，该行的 `IngredientActorClass` 指回番茄蓝图类。 |

## 可调整配置

在 UE 内容浏览器打开 `DT_FoodID`，选择物品行。以下以番茄行 `0` 为例。

| 字段 | 番茄行当前值 | 用途 |
| --- | --- | --- |
| `RowName` / `ItemID` | `0` / `0` | 行名为纯数字时优先作为物品 ID，其他行名回退到行内 `ItemID`。改已有 ID 前，先核对菜谱、蓝图行引用及存档。 |
| `DisplayName` / `ItemDes` | 空 / 番茄 | 食材选择界面优先读取 `DisplayName`，为空时读取 `ItemDes`。现有旧字段是 `FString`。新增玩家文案按项目规范使用 `FText` 或 String Table。 |
| `Icon` | `T_fanqie` | 用于显示番茄的食材图标。 |
| `IngredientActorClass` | `BP_Tomato` | 在食材箱选中该食材时，使用此蓝图类作为食材生成和展示资源来源。类为空、无法加载或物品 ID 不匹配时，该类无法用于食材切换。 |
| `bWildOnly` | `false` | 是否标为野外专属。设为 `true` 后默认限制食材箱生产或商店供应，具体设备的允许开关会影响该限制。 |

## 新增或调整同类物件

1. 创建或打开继承 `AItemActor` 的物件蓝图，设置网格、材质、碰撞及交互相关组件。
2. 在 `DT_FoodID` 填对应行，配置图标与 `IngredientActorClass`。在蓝图的 Class Defaults 将 `ItemInfoRow` 指向同一行，核对蓝图解析得到的物品 ID。已有摆放实例如有覆盖，也要检查实际引用。
3. 保存表格、编译并保存蓝图，重新开启 PIE。若使用食材箱选择，先满足解锁和库存条件，再核对可选项、图标、真实生成的蓝图以及拾取行为。在场景直接摆放的物件也要验证碰撞与交互。

## Kitchen_New 鸡舍摆放

在 `/Game/_BLOCKOUT/Kitchen_New` 的世界大纲里移动鸡舍实例，保存关卡中的 Actor 位置。初始摆放和运行时下蛋分别由关卡实例和现有鸡蓝图提供。

| 摆放对象 | 蓝图 | 关卡实例与当前数量 |
| --- | --- | --- |
| 可拾取鸡蛋 | `/Game/_Demo/Blueprints/Pickable/BP_Egg`，食材 ID `2` | `Farm_Egg_03`～`05` 是新增实例。初始共 5 个。 |
| 会下蛋的鸡 | `/Game/_Demo/Blueprints/Animal/Chicken/BP_Chicken` | `Farm_Chicken_04`～`06` 是新增实例。初始共 6 只，沿用鸡舍现有的下蛋设置。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-24 | 补建系统说明，记录食材表与交互蓝图的接入方式。 | 记录 `DT_FoodID` 的 `0` 行和 `BP_Tomato`。 | 在编辑器中只读核对了表行、蓝图父类与互相引用。生成和拾取待 PIE 验证。 |
| 2026-12-24 | 在 `Kitchen_New` 鸡舍旁新增 3 个鸡蛋和 3 只鸡，初始鸡蛋从 2 增到 5，鸡从 3 增到 6。 | 六个关卡实例，鸡和蛋沿用原蓝图。 | 重新打开关卡核对数量和蓝图设置。在 PIE 中确认六个新增实例生成，并实际按 E 拾取 `Farm_Egg_04`。 |
