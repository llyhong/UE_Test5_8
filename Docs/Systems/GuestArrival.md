# 顾客来访与排程

经营期间，`AGuestManager` 负责来客生成、客流节奏和在场人数限制。在启用排程且当天有可用行时，按天数和顺序生成顾客，排程用尽后当天停止按该排程自动来客。当天没有可用排程时，沿用普通间隔、波峰和备料窗口的规则。生成后的接单、就座与用餐由顾客及其他经营系统执行。

| 入口 | 位置与职责 |
| --- | --- |
| `AGuestManager` | [GuestManager.cpp](../../Source/Shoot/Private/NPC/GuestManager.cpp) 的 `PrepareArrivalSchedule`、`TickArrivalSchedule`、`ChooseGuestProfile` 负责读表、排程和抽选。 |
| `BP_GuestManger` | `/Game/_Demo/Blueprints/Guest/BP_GuestManger`，继承 C++ `AGuestManager`，类默认值绑定排程、顾客档案表和顾客蓝图。 |
| `BP_Guest` | `/Game/_Demo/Blueprints/Guest/BP_Guest`，继承 C++ `AGuestCharacter`，由管理器的 `GuestClass` 生成，顾客档案提供具体角色外观等信息。 |
| 进店生成与寻路 | `AGuestManager::SpawnGuestById` 把 `ArrivalSpline` 起点先投影到可行走导航面再加胶囊半高；`AGuestCharacter::FollowRoute` 在切换路径点时才把样条目标点投影到导航面并缓存为 `RouteGoal`，以 65cm 步进推进、接受半径 4cm，路径结束或停滞 2s 才重新寻路，保证行走连续不顿挫。 |

到 `BP_TimeSystem.CloseHour` 时显示打烊牌。若还有已接待的客人，时钟进入收尾，`AGuestManager::IsAdmissionStopped` 停止进新客。`bStopAdmissionBeforeClose` 控制到点前的提前停客窗口。正在带位的客人可以继续入座，日结等到店内客人离店后触发。

## 来客时间、角色与概率

| 配置表与行结构 | 行或字段 | 如何调 |
| --- | --- | --- |
| `/Game/_Demo/Data/DT_GuestArrivalSchedule` · [FGuestArrivalRow](../../Source/Shoot/Public/NPC/GuestArrivalSchedule.h) | `Day`、`ArrivalOrder` | 选择对应赛季天数及当天顺序，均从 1 开始。新行沿用 `D1_01` 这类命名。 |
| 同上 | `ArrivalIntervalSeconds` | 第一组以开门流程为起点，后续以此前一组最后一位顾客生成成功为起点，单位为实际秒。给新行填写正数 `ArrivalOrder`，使其使用秒数列。首组间隔至少 0.1 秒，后续组间与同组内的最短来客间隔当前为 4 秒。 |
| 同上 | `Count` | 该组的目标顾客数，编辑器范围 1–10。到达在场容量或未接单上限时会推迟重试。 |
| 同上 | `GuestProfileId` | 填顾客档案表的行名，为该组指定角色档案。留空或指定无效档案时走随机抽选。 |
| `/Game/_Demo/Data/DT_GuestProfiles` · [FGuestProfileRow](../../Source/Shoot/Public/NPC/GuestProfile.h) | `GuestType`、`Weight`、`Mesh` | `GuestType` 决定普通池或特殊池。普通和特殊池都有候选时先按特殊顾客总概率选池，池内按 `Weight / 同池有效权重总和` 抽选。权重小于等于 0 或未填网格的行会跳过。只有一个池有候选时使用该池。有效的指定档案优先于随机结果。 |
| 同上 | `DisplayName` | 对应顾客的显示名称，使用 `FText`。 |

例如，要调第 1 天第二位顾客的间隔，在 UE 打开 `DT_GuestArrivalSchedule`，选 `D1_02`，编辑 `ArrivalIntervalSeconds`。核对时原值约为 20.669 秒。保存后重新启动 PIE，再进入第 1 天开门流程。排程按天构建，测试修改时用新的 PIE 会话避免沿用当天的排程进度。

## 现有蓝图配置入口

以下字段当前在 `BP_GuestManger` 的 Class Defaults（类默认值）。数值为已读取的蓝图类默认值，关卡实例可能有自己的覆盖。修改下列玩法字段时，按[项目 AI 工作说明](../../AGENTS.md)迁入配置表并在这里更新入口。

| 字段 | 已查类默认值 | 影响 |
| --- | --- | --- |
| `bAutoSpawn`、`bUseArrivalSchedule` | 均为 `true` | 自动生成总开关、每日排程开关。 |
| `SpecialGuestChance` | `0.2` | 概率范围 `0~1`。普通池和特殊池都可用时，随机客人进入特殊池的概率为 20%。 |
| `SpawnInterval` | 16 秒 | 普通来客的基础间隔，适用于相应的非排程分支。 |
| `MaxGuests`、`MaxGuestsHardCap`、`MaxUnorderedGuestsBeforePause` | 6、30、3 | 基础在场上限、在场硬上限、暂停来客的未接单人数阈值。 |
| `RushBannerText`、`PrepWindowText`、`BusinessOpenText`、`BusinessClosedText` | 客流波峰来袭！、备料时间、OPEN、CLOSED | 波峰、备料、开门与关门的标题。相关副文案可在对应的 `Description` 字段查看。 |
| `ArrivalScheduleTable`、`GuestProfileTable`、`GuestClass` | 两张上表所列的 DataTable、`BP_Guest` | 管理器读取的排程、顾客档案与生成类。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-24 | 补建系统说明，记录排程、顾客抽选与现有调参入口。 | 记录 `DT_GuestArrivalSchedule`、`DT_GuestProfiles` 与顾客蓝图的接入方式。 | 查阅代码并在编辑器中只读核对了排程行和蓝图类默认值。关卡实例与实际客流待 PIE 验证。 |
| 2026-12-24 | 打烊收尾时停止进新客，已经接待的客人可继续入座和点单。 | 沿用 `CloseHour`、`bStopAdmissionBeforeClose` 和现有顾客蓝图。 | `DayTwoKitchenOrders` 验证打烊停止进客，已接待客人仍可入座、点单、上菜和收款。 |
| 2026-12-24 | 缩短第 2 天引导三单完成后到打烊前的来客间隔。 | `DT_GuestArrivalSchedule.D2_04` `ArrivalIntervalSeconds` 由 `88.823` 改 `6`；`D2_05`~`D2_10` 由 `12.115/12.116/84.808/24.23/12.116/12.115` 改 `8`。`D2_01`~`D2_03` 保持 `0.1/4/4`，引导 3 组不变。 | 重开进程读表复核 245 行、仅 D2_04~D2_10 变化；`Shoot.Gameplay.DayTwoKitchenOrders` 通过。PIE 实机客流待验证。 |
| 2026-12-25 | 修复进店样条点低于起伏地形时客人生成在地面以下、走不到门口的问题。 | `GuestManager.cpp`（生成点投影 + 胶囊半高）与 `GuestReception.cpp::FollowRoute`（目标点投影、接受半径 4→24、`bAllowPartialPath` false→true）；沿用 `ArrivalSpline` 与场景 NavMesh，无资产或配置表改动。 | Live Coding 编译成功；`Shoot.Gameplay.OpeningSignGuestArrival` 通过。PIE 实机进门动线待验证。 |
| 2026-12-25 | 修复客人沿进店/离场样条行走时周期性顿挫的问题：接受半径 24→4（小于 24 的 waypoint 推进阈值，切换时不再停稳再起步）；导航投影由每帧改为仅在切换路径点时执行一次并缓存 `RouteGoal`；`MoveToLocation` 由每秒无条件重发改为仅在路径结束或停滞 2s 时重发；终点到达半径 10→12。 | `GuestCharacter.h`（新增 `RouteGoal`、`CachedGoalRouteDistance`），`GuestReception.cpp`（`AwaitReception`/`FollowRoute`），`GuestCharacter.cpp`（`StartLeaving` 重置缓存）；沿用 `ArrivalSpline`/`DepartureSpline` 与场景 NavMesh，无资产或配置表改动。 | UBT 启动编译器进程异常（退出码 9666/5），按 UBT 生成的响应文件手动编译 16 个源文件并链接 `UnrealEditor-Shoot.dll` 通过；`Shoot.Gameplay.DayTwoKitchenOrders`、`Shoot.Gameplay.OpeningSignGuestArrival` 均通过。PIE 实机进门/离场动线待验证。 |
