# 母鸡下蛋与地面鸡蛋

鸡舍里的母鸡（`BP_Chicken`）会定时在脚边地面生成可拾取的鸡蛋（`BP_Egg`），供第一天「带篮子捡鸡蛋」等任务采集。鸡蛋不是摆在地上的静态装饰，而是由 C++ `AAnimalCharacter` 在运行时用射线找地面后生成，生成后关闭物理与碰撞，保持原地不动直到被拾取。

| 入口 | 位置与职责 |
| --- | --- |
| `AAnimalCharacter` | [AnimalCharacter.h](../../Source/Shoot/Public/Animal/AnimalCharacter.h)、[AnimalCharacter.cpp](../../Source/Shoot/Private/Animal/AnimalCharacter.cpp)：`UpdateEggLaying` 控制回巢、下蛋姿态与间隔；`LayEggOnGround` 做地面射线并生成鸡蛋；`CountNearbyEggs`、`UpdateHenStartle` 提供蛋数上限与受惊补蛋。 |
| `BP_Chicken` | `/Game/_Demo/Blueprints/Animal/Chicken/BP_Chicken`，继承 C++ `AAnimalCharacter`。调参入口在 Class Defaults（分类 `Shoot|Animal|Egg`），关卡实例可覆盖。 |
| `BP_Egg` | `/Game/_Demo/Blueprints/Pickable/BP_Egg`，继承 C++ `AItemActor`，`itemInfoRow` 指向 `DT_FoodID` 第 `2` 行。父蓝图网格为 `/Game/Fab/Egg/egg_fbx/StaticMeshes/egg_fbx`，相对缩放到 `2` 倍，实例缩放也是 `2`。 |
| 关卡摆放 | `/Game/_BLOCKOUT/Kitchen_New` 中 6 个 `BP_Chicken` 实例（3 个带 `345A60AD...` UAID，3 个带 `00FF4B16...` UAID）与 5 个手工摆放的 `BP_Egg` 实例，集中在鸡舍区域约 `X=1700~2300, Y=750~1100`。 |
| 地形与体积 | `Landscape_1`（20 个 `CameraGroundSurface` 碰撞组件）、`PCGVolume_UAID_...`、`NavMeshBoundsVolume`、`CameraAreaVolume_1`。地面射线只应命中真实可行走面，不应命中 Volume 笔刷。 |

## 流程

1. `UpdateEggLaying` 每帧检查 `bLayEggs`、`SpawnActorClasses`、`LayEggRemaining`；新周期仅在 `MaxNearbyEggs` 未满、未逃跑、且母鸡处于回巢范围内时开始。
2. 母鸡走回 `HomeLocation`（`NestRadius` 内），`NestPoseTime` 到达 `1.4s` 时调用 `LayEggOnGround`，随后 `LayEggRemaining = max(5, LayEggInterval ± Jitter)`。
3. `LayEggOnGround` 在母鸡身后 `34cm` 的 5 个角度（`0/-40/40/-75/75`）里挑一个不与已有鸡蛋（2D 距离 `<20cm`）重叠的位置 `Spot`。
4. 从 `Spot` 向下 `240cm` 做 `LineTraceMultiByObjectType(ECC_WorldStatic)`，取最近的**非穿透**、法线 `Z >= 0.7` 的命中作为地面；无有效命中则换下一个角度。
5. 在 `Floor.ImpactPoint` 生成 `BP_Egg`，关闭根组件物理模拟与碰撞，再按 `Body->Bounds` 把网格底面对齐到地面点（约 `-2cm` 容差）。
6. `CountNearbyEggs` 以 `HomeLocation` 为中心、`NearbyEggCheckRadius` 为半径统计未附着的同类鸡蛋；`UpdateHenStartle` 在受惊且 `StartleEggCooldown` 到期时也可补一颗。

**对象查询的坑**：`LineTraceSingleByObjectType` 不看通道响应，只按物体类型过滤。`PCGVolume`、`CameraAreaVolume` 的笔刷是 `ECC_WorldStatic + QueryOnly`（所有通道 Ignore），而 `PCGVolume` 覆盖整张地图；射线从体积内部出发时 Chaos 返回距离为 0 的穿透命中，`ImpactPoint` 等于起点、`ImpactNormal.Z=1`，会被当成地面。因此必须用 Multi 并跳过 `bStartPenetrating` 的命中。

## 可调整配置

以下均在 `BP_Chicken` 的 Class Defaults；数值为 2026-12-25 在编辑器中读取的蓝图类默认值。本系统暂无独立 DataTable，调参入口保持为蓝图类默认值与关卡实例覆盖值。

| 字段 | 类默认值 | 关卡实例值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- | --- |
| `Lay Eggs` (`bLayEggs`) | `true` | `true` | 下蛋总开关。关闭后 `UpdateEggLaying`、`UpdateHenStartle` 均不生成鸡蛋。 | 每帧读取；关闭后 `bAutoSpawn` 自动生成的普通动物逻辑才启用。 |
| `Spawn Actor Classes` (`SpawnActorClasses`) | `[BP_Egg_C, weight=1]` | 同类 | 可生成物类与权重，须继承 `AActor`；`PickSpawnClass` 取第一个有效类。 | 空数组时 `UpdateEggLaying` 直接返回 false，不生成任何东西。 |
| `Lay Egg Interval` (`LayEggInterval`) | `60` | `17` | 秒，`>=1`。下蛋周期基准。 | 每轮结束取 `max(5, Interval ± Jitter)`；关卡实例已调快到 `17`。 |
| `Lay Egg Interval Jitter` (`LayEggIntervalJitter`) | `15` | 默认 | 秒，`>=0`。周期随机抖动。 | 与 `LayEggInterval` 一起生效。 |
| `Max Nearby Eggs` (`MaxNearbyEggs`) | `2` | 默认 | 个，`-1` 表示不限。以 `HomeLocation` 为圆心的同类鸡蛋数上限。 | 达到上限时 `LayEggRemaining = 4` 并跳过本轮。 |
| `Nearby Egg Check Radius` (`NearbyEggCheckRadius`) | `600` | 默认 | cm，`>=0`，实际取 `max(该值, WanderRadius+75)`。 | 统计与上限判断共用。 |
| `Wander Radius` (`WanderRadius`) | `1000` | `155` | cm。漫游半径，也决定回巢判定与蛋数统计下限。 | 关卡实例已收紧到 `155`，鸡蛋集中在鸡舍。 |
| `Startle Egg Cooldown` (`StartleEggCooldown`) | `25` | 默认 | 秒，`>=0`。受惊补蛋冷却。 | `Now >= NextStartleEggTime` 且蛋数未满时才补。 |
| `Max Spawn Count` (`MaxSpawnCount`) | `-1` | `-1` | 个，`-1` 不限；该母鸡累计产蛋上限。 | 达到上限后 `LayEggOnGround` 直接返回 nullptr。 |

`BP_Egg` 的类默认值 `bSimulatePhysics=true`、`CollisionEnabled=PhysicsOnly`、`objectType=ECC_WorldDynamic`、`interactionRadius=44`、`interactionCenterHeight=60`。`LayEggOnGround` 生成后会立刻 `SetSimulatePhysics(false)` + `SetCollisionEnabled(NoCollision)`，所以运行时鸡蛋不参与物理与射线；手工摆放的关卡实例不会被这段代码改动。

## 验证

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 鸡蛋落地 | 重开 PIE 等约 30s，等 `BP_Egg_C_0...` 生成，逐一比对网格底面 Z 与同 XY 向下射线命中的地面 Z，偏差应在几 cm 内。 | 2026-12-25 修复后 PIE 采样 4 颗运行时鸡蛋，底面与地面偏差均为 `-2.0cm`，无悬空。修复前 6 颗底面恒定在 `-186cm` 左右（母鸡胶囊中心高度），相对实际地面 `-274 ~ -37cm`，悬空 `88~89cm` 或埋入 `85~149cm`。 |
| 蛋数上限 | 长时间 PIE 后统计鸡舍内同类鸡蛋数不超过 `MaxNearbyEggs` 乘母鸡数，且不出现重叠。 | 代码路径已核对；未做长时压测。 |
| 坏配置 | 清空 `SpawnActorClasses` 或关闭 `bLayEggs` 后不应生成鸡蛋、不应报错。 | 代码路径已核对，未实机注入坏值。 |
| 手工摆放的鸡蛋 | 关卡里 5 个带 UAID 的 `BP_Egg` 实例由编辑器摆放，不受运行时射线影响。 | 2026-12-25 只读核对：`(1725,975,-129.5)` 底面比附近面高 `38.7cm`，`(2025,975,-136.0)` 底面比附近面低 `44.3cm`，另有 3 颗与地形/平台有 `0~102cm` 偏差。需在编辑器里按地面高度重新摆放；本次未改动任何 `.uasset`。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-25 | 补建系统说明，记录母鸡下蛋流程、调参入口、地面射线约束与手工摆放鸡蛋的区别。 | 无资产改动；登记 `BP_Chicken`、`BP_Egg`、鸡舍关卡实例与相关 Volume 的接入方式。 | 查阅代码并在编辑器中只读核对了类默认值、关卡实例与碰撞配置。 |
| 2026-12-25 | 修复运行时生成的鸡蛋全部浮在空中：`LayEggOnGround` 的 `LineTraceSingleByObjectType(ECC_WorldStatic)` 起点位于覆盖整图的 `PCGVolume` 笔刷内部，返回距离 0 的穿透命中（旧值：`Floor.ImpactPoint` = 母鸡胶囊中心约 `-186cm`；新值：真实地面约 `-274 ~ -37cm`）。 | [AnimalCharacter.cpp](../../Source/Shoot/Private/Animal/AnimalCharacter.cpp) `LayEggOnGround`：改用 `LineTraceMultiByObjectType` 并取最近的 `!bStartPenetrating && ImpactNormal.Z >= 0.7` 命中，后续生成点、底面对齐改读 `Floor->ImpactPoint`。无资产或配置表改动。 | Live Coding 编译成功（UBT `Result: Succeeded`，生成 `UnrealEditor-Shoot.patch_0`）；重开 PIE 采样 4 颗运行时鸡蛋，底面与地面偏差均 `-2.0cm`。手工摆放的 5 颗关卡鸡蛋未处理，偏差见上表。 |
