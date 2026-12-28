# 玩家起始金币与新游戏进度

入口见[系统文档索引](README.md)。本系统属于**玩家 / 经济进度**，不依赖也不写入新手引导系统（引导只读 `economySystem` 的余额与道具）。

## 功能与流程

- 玩家第一次玩这个游戏、**新建游戏且不使用存档**时，游戏赠送一笔起始金币，当前为 `5000`。进入游戏即可在商城 / HUD 看到。
- 之后每天营业赚取的金币在这个基础上不停往上累加；消费（买榨汁机、食材等）也从同一余额扣除。
- 只在 `UBaseGameInstance::InitializeNewGame()`（由 `NewGameData()` 或 `BP_TutorialTaskManager.DebugStartDay` 直接启动 Kitchen_New 的临时进度调用）写入**新创建**的 `UMySaveGame::Money`，再由 `UEconomySystem::Load()` 读入 `Money`。
- `LoadGameData()` 读取已有存档时直接恢复存档里的余额，**不重复发放**；旧存档里没有该字段也不受影响（只在新存档创建时赋值）。
- 直接启动 Kitchen_New 的调试会话使用 `bUseTemporaryKitchenProgress=true`：赠送金币在本次 PIE 会话内生效，但不写正式存档槽 `SaveSlot_01`。

## 实现与资源

| 类型 | 类名、路径或资产 | 职责与接入方式 |
| --- | --- | --- |
| C++ | `Source/Shoot/Game/BaseGameInstance.h` / `.cpp`，`UBaseGameInstance` | 持有蓝图可配的 `NewGameStartingCoin`；`InitializeNewGame()` 写新存档、`CreateDefaultPlayerInfo()` 同步 `playerInfo.Coin` |
| C++ | `Source/Shoot/Public/Game/EconomySystem.h`、`Source/Shoot/Private/Game/EconomySystem.cpp` | `UEconomySystem::Load()` 从 `curSaveGameData->Money` 读余额；`AddMoney()` / `SpendMoney()` / `BuyItem()` 在其上累加或扣减；`Save()` 回写存档 |
| C++ | `Source/Shoot/Public/MySaveGame.h`，`UMySaveGame::Money` | 玩家金币持久化字段（由 `UGameplayStatics::SaveGameToSlot` 序列化，存档槽 `SaveSlot_01`） |
| 蓝图 | `/Game/_Demo/Blueprints/Game/DemoGameInstance`（父类 `UBaseGameInstance`，`Config/DefaultEngine.ini` 的 `GameInstanceClass`） | **调参入口**：类默认值 → `Shoot|PlayerInfo` → `New Game Starting Coin` |
| 存档 | `SaveSlot_01`，`UMySaveGame::Money`、`playerInfo.Coin`（`FPlayerInfo`，仅同步显示用，不参与结算） | 读档时恢复；`bUseTemporaryKitchenProgress` 时不落盘 |

## 可调整配置

| UE 资产 | 行名或选择条件 | 字段 | 默认值或当前值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- | --- | --- |
| `/Game/_Demo/Blueprints/Game/DemoGameInstance` 类默认值 | `Default__DemoGameInstance_C` | `New Game Starting Coin`（`UBaseGameInstance::NewGameStartingCoin`） | `5000` | 金币，`ClampMin=0`；代码内负值按 `0` 处理 | 每次 `NewGameData()` / `InitializeNewGame()` 读蓝图类默认值写入新存档；改完编译并保存蓝图，重开 PIE 或新建游戏生效。未配置时用 C++ 默认 `5000`。 |

- 打开内容浏览器 → `/Game/_Demo/Blueprints/Game/DemoGameInstance` → 「类默认值」→ 搜索 `New Game Starting Coin` → 改成任意非负整数 → 编译保存蓝图 → 从开始菜单新建游戏或直接启动 Kitchen_New，查看金币。
- 这是**蓝图类默认值**，不是配置表、不是引导表、不是关卡实例值；无需改 `DT_TutorialTasks` 或任何 `.uasset` 里的数值。
- `playerInfo.Coin` 只是 `FPlayerInfo` 的遗留字段，创建默认玩家信息时同步成同一数值，不参与实际收支；实际余额以 `economySystem->GetMoney()` 为准。
- 异常 / 兼容：起始金币为负时按 `0`；`curSaveGameData` 为空时不会发放（下一次 `InitializeNewGame` 才发）；已有存档读档时不覆盖余额。

## 交互蓝图

| 物件和蓝图路径 | C++ 父类 | 配置表、行及类引用字段 | 摆放、生成和交互方式 |
| --- | --- | --- | --- |
| `/Game/_Demo/Blueprints/Game/DemoGameInstance` | `UBaseGameInstance`（`UGameInstance`） | 无表；字段 `NewGameStartingCoin` | 由 `Config/DefaultEngine.ini` 的 `GameInstanceClass` 指定，全局唯一；不摆放、不生成 Actor |

## 验证

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 默认行为 | 新建无存档游戏，`economySystem->GetMoney() == 5000`，`curSaveGameData->Money == 5000`，`playerInfo.Coin == 5000` | `Shoot.Gameplay.NewPlayerStartingCoin` 通过（2026-12-28） |
| 累加 | 在 5000 基础上 `AddMoney(300)`，余额 5300 | 同上，通过 |
| 配置生效 | 把 `NewGameStartingCoin` 改为 `1234` 后重新 `NewGameData()`，余额 1234 | 同上，通过（等价于改蓝图类默认值） |
| 读档兼容 | 存档里余额 77，`economySystem->Load()` 后仍是 77，不重复发放 | 同上，通过 |
| 资产复核 | 独立命令行进程读 `DemoGameInstance` CDO 的 `new_game_starting_coin` | 返回 `5000`（2026-12-28） |
| 实机 | 编辑器内新建游戏查看 HUD / 商城金币，营业后余额增长 | 待人工 PIE 验证 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-28 | 新增玩家新游戏起始金币：由 `0` 改为 `5000`，只在新建无存档游戏发放，读档不重复发放，营业收益在此基础上累加。与新手引导系统解耦，放到玩家 / 经济侧。 | `UBaseGameInstance` 新增 `EditAnywhere, BlueprintReadWrite` 字段 `NewGameStartingCoin=5000`（`Shoot|PlayerInfo`）；`InitializeNewGame()` 写 `curSaveGameData->Money`，`CreateDefaultPlayerInfo()` 写 `playerInfo.Coin`；`DemoGameInstance` 蓝图无资产改动（新字段由 C++ 默认值提供）。未改 `DT_TutorialTasks`、`DT_Menu` 等配置表。 | UBT 完整编译 `ShootEditor` 成功、主 DLL 部署；`Shoot.Gameplay.NewPlayerStartingCoin` 通过；全套 39 个 `Shoot.Gameplay` 无崩溃，仅既有基线失败 `Glade.BuildingUnlock`、`DiscoveryLesson`、`KitchenFridge`、`NPCInteraction`。实机 PIE 待验证。 |
