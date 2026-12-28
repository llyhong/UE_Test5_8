# 系统文档索引

AI 接手项目先读[项目 AI 工作说明](../../AGENTS.md)。新增系统时使用[系统文档模板](TEMPLATE.md)，并在下表登记。修改已有系统时，直接更新表内链接指向的说明。

| 系统 | 系统说明 | UE 调整入口 |
| --- | --- | --- |
| 新手引导 | [新手引导系统](../../新手引导系统.md)、[新手引导高亮配置](../../Content/_Demo/Data/Tutorial/新手引导高亮配置.md) | `/Game/_Demo/Data/Tutorial/DT_TutorialTasks`、`DT_TutorialSpotlights` |
| 顾客来访与排程 | [顾客来访与排程](GuestArrival.md) | `/Game/_Demo/Data/DT_GuestArrivalSchedule`、`/Game/_Demo/Data/DT_GuestProfiles` |
| 交互物件与食材 | [交互物件与食材](InteractableItems.md) | `/Game/_Demo/Data/Menu/DT_FoodID` |
| 母鸡下蛋与地面鸡蛋 | [母鸡下蛋与地面鸡蛋](HenEggLaying.md) | `/Game/_Demo/Blueprints/Animal/Chicken/BP_Chicken` 类默认值与鸡舍关卡实例（`Shoot|Animal|Egg`）；`/Game/_Demo/Blueprints/Pickable/BP_Egg` |
| 昼夜与天空光照 | [昼夜与天空光照](DayNightCycle.md) | `/Game/_Demo/Blueprints/Level/BP_TimeSystem` 类默认值（`Always Daylight` 等）；关卡天空 Actor `BP_StylizedSkyShoot` |
| 角色相机与俯视区域 | [角色相机与俯视区域](CharacterCamera.md) | `/Game/_Demo/Blueprints/Character/BP_RobotCharacter` 类默认值（`Use Topdown Camera` 等）；关卡 `CameraAreaVolume_1` |
| 菜单窗口与 HUD 可见性 | [菜单窗口与 HUD 可见性](MenuWindows.md) | 纯 C++ 布局常量 `MenuNavigation::SetMenuWindow()` 与 `EWidgetZOrder::TaskList`（无配置表）：今日菜单 / Tab 统一界面的居中大窗口尺寸（74% × 82%）与任务清单最上层 |
| 营业节奏、订单与经营机制 | [营业忙乱机制配置](../../营业忙乱机制配置.md) | `/Game/_Demo/Data/Menu/DT_Menu`。其他入口见对应章节的实现状态与配置说明。 |
| 玩家起始金币与新游戏进度 | [玩家起始金币与新游戏进度](PlayerProgress.md) | `/Game/_Demo/Blueprints/Game/DemoGameInstance` 类默认值 `New Game Starting Coin`（`Shoot|PlayerInfo`，当前 `5000`） |

在 UE 内容浏览器搜索表名或按资产路径打开。先按系统说明找到对应行和字段，编辑并保存，再按文档里标注的时机验证。已存在但尚未登记的系统，在首次修改时补建说明并加入本表。
