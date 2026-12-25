# 菜单窗口与 HUD 可见性

入口见[系统文档索引](README.md)。

## 功能与流程

- **Tab 统一界面**（`UPlayerMenuWidget`）：商城 / 小店成长簿 / 食材图鉴 / 食谱图鉴 / 角色五个页签，按 `Tab` 开关，`Esc`、左右方向键、两侧 ‹ › 与页签按钮切换页面。
- **今日菜单**（`UGateMenuWidget`）：靠近入口门牌按 `E` 打开，可上架 / 下架菜品、设主厨推荐、营业 / 打烊，`E` / `Esc` / 返回按钮关闭。
- 两者现在都显示成**屏幕居中的大窗口**：左右各留 `13%`、上下各留 `9%`，即 `74% × 82%`，接近参考的大面板，四周仍露出关卡画面和 HUD。窗口内继续用 `1600×900` 设计尺寸 + `ScaleToFit` 等比缩放。
- **任务列表永远在最上面**：`UTutorialGuideWidget`（左上角每日任务清单）独立挂到玩家屏幕的 `EWidgetZOrder::TaskList = 3000`，高于所有菜单窗口（20/120/300）、菜谱册（300）与照片剧情（2000）。菜单放大到 `74% × 82%` 后，左上清单即使与窗口边缘重叠也浮在窗口之上，不会被盖住；菜谱册 / 冰箱界面的 `ModalHud::Hide()` 也会跳过清单所在的层，不再把它一起折叠。清单为 `SelfHitTestInvisible`，不吞窗口内的点击。
- 打开菜单时仍由各自控件切换 `FInputModeUIOnly` 并显示鼠标；关闭后由 `MenuNavigation::RestoreGameInput` 恢复游戏输入。键位、页签、菜品上架 / 营业等玩法逻辑均未改。
- 今日菜单此前会调用 `ModalHud::Hide()` 隐藏整个视口 HUD 层；现在不再隐藏，任务清单与订单卡片才会在窗口外显示。窗口之外没有遮罩或模糊，点击也不会被菜单空白处吞掉（根画布 `SelfHitTestInvisible`）。

## 实现与资源

| 类型 | 类名、路径或资产 | 职责与接入方式 |
| --- | --- | --- |
| C++ | [MenuNavigation.h](../../Source/Shoot/Private/UI/MenuNavigation.h)、[MenuNavigation.cpp](../../Source/Shoot/Private/UI/MenuNavigation.cpp) 的 `MenuNavigation::SetMenuWindow(UCanvasPanelSlot*)` | **唯一尺寸入口**：把铺满整屏的层改为居中窗口锚点 `(.13,.09,.87,.91)`；`Slot` 为空直接返回。 |
| C++ | [BaseLevelBP.h](../../Source/Shoot/Public/Game/BaseLevelBP.h) 的 `EWidgetZOrder` | 新增 `TaskList = 3000`，注释写明高于菜单 20/120/300、菜谱 300、照片剧情 2000，是「任务列表永远在最上面」的唯一层级常量。 |
| C++ | [HUDWidget.cpp](../../Source/Shoot/Private/UI/HUDWidget.cpp) `UHUDWidget::EnsureTutorialGuide()` | 不再把清单并入 `WBP_HUD` 画布（旧：画布内 `ZOrder=60`、回退 `AddToPlayerScreen(60)`），改为 `AddToPlayerScreen(EWidgetZOrder::TaskList)`；生命周期仍由 `GTutorialGuides` 管理，分屏时 HUD 只有一份，清单也只显示一次。 |
| C++ | [TutorialGuideWidget.cpp](../../Source/Shoot/Private/UI/TutorialGuideWidget.cpp) `UTutorialGuideWidget::EnsureForPlayer()` | 独立挂载路径的 ZOrder 由 `60` 同步改为 `EWidgetZOrder::TaskList`；唯一实例仍由 `GSharedGuide` 保证。 |
| C++ | [FridgeHudMask.cpp](../../Source/Shoot/Private/UI/FridgeHudMask.cpp) `ModalHud::Update()` | 菜谱册 / 冰箱界面用 `ModalHud::Hide()` 折叠视口其它层；现在跳过任务清单所在的层，保证清单不被这些界面隐藏，是「永远在最上面」的另一半。 |
| C++ | [PlayerMenuWidget.cpp](../../Source/Shoot/Private/UI/PlayerMenuWidget.cpp) `UPlayerMenuWidget::RebuildWidget()` | 统一界面外壳的 `ScreenFit`（页签条 / 箭头 / 关闭 / 提示 / 图鉴）与图鉴页纸背景 `GuidePaper` 都调用 `SetMenuWindow`。 |
| C++ | [ShopScreenWidget.cpp](../../Source/Shoot/Private/UI/ShopScreenWidget.cpp) `UShopScreenWidget::RebuildWidget()` | 商城页 `BackdropBlur`、`Veil`、`ScreenFit` 三层同尺寸窗口；`ApplyHostedChrome()` 只改显隐，不改锚点。 |
| C++ | [ShopGrowthWidget.cpp](../../Source/Shoot/Private/UI/ShopGrowthWidget.cpp) `UShopGrowthWidget::RebuildWidget()` | 成长簿页 `GrowthBackdropBlur`、`Backdrop`、`ScreenFit` 三层同尺寸窗口；纪念章提示 `StampPanel` 仍按屏幕左下角定位，不随窗口缩放。 |
| C++ | [GateCounter.cpp](../../Source/Shoot/Private/Machine/GateCounter.cpp) `UGateMenuWidget::RebuildWidget()` / `Open()` | 今日菜单纸背景与 `ScaleBox` 同尺寸窗口；`Open()` 删除 `HudMask = ModalHud::Hide(*this)`（旧值），`NativeDestruct()` 的空 `HudMask.Reset()` 保留但无副作用。 |
| 关卡或蓝图 | 无 | 纯 C++ UMG 布局，不需要在 `Kitchen_New` 或蓝图中接入；菜单窗口自身的 ZOrder 未改（今日菜单 300，统一界面外壳 120，托管页 20，HUD 0），任务清单单独占 3000。 |

## 可调整配置

**没有 UE 配置表**：窗口尺寸与任务清单层级是界面布局常量，不是玩法数值，分别集中在 `MenuNavigation::SetMenuWindow()` 与 `EWidgetZOrder` 里。改一处即同步所有菜单窗口，避免各页面尺寸不一致。

| 入口 | 字段 | 默认值或当前值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- | --- |
| `MenuNavigation::SetMenuWindow()` | `FAnchors` 最小 X | `.13` | 视口宽度比例 `0~1`；左右对称才居中，改小时窗口变宽、左右留白变少。 | 各控件 `RebuildWidget()` 时写入 `UCanvasPanelSlot`；已创建的控件不会自动更新，需重开 PIE 或重建控件。 |
| 同上 | `FAnchors` 最小 Y | `.09` | 视口高度比例 `0~1`；上下对称才居中。 | 同上。 |
| 同上 | `FAnchors` 最大 X / 最大 Y | `.87` / `.91` | 与最小值的差即窗口宽高（当前 `74% × 82%`）。 | 同上；越界锚点由 UMG 按视口裁剪，不另做校验。 |
| 同上 | `SetOffsets(FMargin(0))`、`SetAlignment(0,0)`、`SetAutoSize(false)` | 固定 | 拉伸锚点下四边留白为 0，保证窗口严格贴合锚点矩形。 | 同上。 |
| `EWidgetZOrder`（`BaseLevelBP.h`） | `TaskList` | `3000` | 整数 ZOrder；必须大于所有可能覆盖清单的界面层（当前最大其它值 `2000`）。 | `AddToPlayerScreen()` 时读取；值过小会把清单压回菜单之下。 |

窗口内仍使用 `1600×900` 设计尺寸 + `UScaleBox(EStretch::ScaleToFit)` 等比缩放：内容按比例缩小并在窗口内居中，页签、卡片与按钮的相对位置不变。设计尺寸、字号、页签宽度等仍是各自 `RebuildWidget()` 里的 C++ 常量，未迁移到配置表。

判断"任务列表是否可见"的几何依据：每日任务清单在 `UTutorialGuideWidget` 的 `(30,204)`，宽度为 `clamp(视口宽 × .29, 220, 410)`；当前窗口左右各留 `13%`，在常见视口下清单会与窗口左边缘部分重叠。重叠处不再依赖留白，而由 `TaskList=3000` 保证清单浮在窗口之上；清单 `SelfHitTestInvisible`，不影响其下按钮点击。

## 交互蓝图

不适用：本次涉及的控件都是纯 C++ 构造的 `UCommonActivatableWidget` / `UUserWidget`，没有可打开的 WBP 子类，也没有生成类或类引用配置。

## 验证

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 编译 | UBT 完整编译 `ShootEditor Win64 Development`，生成最终 `UnrealEditor-Shoot.dll`。 | 2026-12-25 UBT `Result: Succeeded`（含 `FridgeHudMask.cpp` 等 5 个 action），主 DLL 晚于全部改动源码；编辑器重启后加载。 |
| Tab 统一界面大小接近参考面板且居中 | 重开 PIE 后按 `Tab`，菜单应为居中大窗口，约占视口 `74% × 82%`，四周露出关卡画面；左上角每日任务文字仍可见；再按 `Tab` 可关闭。 | 2026-12-25 Kitchen_New PIE 截图实测：窗口约占视口 `73% × 79%`（与参考图约 `75% × 81%` 接近），页签 / 卡片在窗口内，窗口外左上任务文字与关卡画面可见；再按 `Tab` 正常关闭。 |
| 任务列表在最上层 | 菜单窗口放大后，左上每日任务清单与窗口重叠时仍显示在窗口之上；菜谱册 / 冰箱界面打开时也不被 `ModalHud` 折叠。 | 代码路径由 `EWidgetZOrder::TaskList=3000` 与 `ModalHud::Update()` 跳过清单层共同保证；PIE 截图确认清单在 Tab 菜单打开时可见。**与窗口边缘重叠的极端视口、菜谱册 / 冰箱界面未单独取样**。 |
| 今日菜单非全屏且任务列表可见 | 在 Kitchen_New 走到入口门牌按 `E`，确认同样是居中大窗口、左上任务清单未被隐藏、`营业/打烊` 按钮与菜品卡片可点。 | 代码路径与 Tab 界面共用 `SetMenuWindow`，编译通过；**待人工在门口按 E 实机确认**。 |
| 关闭、异常与兼容 | 关闭菜单后恢复游戏输入；窗口外点击不被吞；托管页面切换页签时背景层尺寸一致。 | Tab 界面已验证关闭恢复；页签切换与今日菜单为待验证项。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-25（首次） | 新增统一窗口尺寸入口，把「今日菜单」与「按 Tab 的菜单」从整屏界面改成居中窗口（旧 `.24,.10,.76,.90` = `52% × 80%`），并让今日菜单不再隐藏 HUD，保证任务列表可见；界面保持居中、玩法逻辑与键位不变。 | `MenuNavigation.h/.cpp` 新增 `SetMenuWindow()`；`PlayerMenuWidget.cpp`(2 处)、`ShopScreenWidget.cpp`(3 处)、`ShopGrowthWidget.cpp`(3 处)、`GateCounter.cpp`(2 处) 的全屏锚点改为调用该函数；`UGateMenuWidget::Open()` 删除 `ModalHud::Hide(*this)` 并移除 `UI/ModalHudMask.h` 引用。无 `.uasset`、配置表、关卡或蓝图改动。 | Live Coding 成功（`patch_1`）；PIE 中 Tab 界面截图确认居中非全屏、任务文字可见、可关闭。 |
| 2026-12-25（本次） | 按参考面板把两个菜单界面放大到接近全屏的大窗口（旧 `52% × 80%` → 新 `74% × 82%`），并把每日任务清单独立挂到最上层，实现「任务列表永远在最上面」（含菜谱册 / 冰箱界面不再折叠清单）。 | `SetMenuWindow()` 锚点 `.24,.10,.76,.90` → `.13,.09,.87,.91`；`BaseLevelBP.h` 的 `EWidgetZOrder` 新增 `TaskList=3000`；`HUDWidget.cpp::EnsureTutorialGuide()` 删除并入 `WBP_HUD` 画布（`ZOrder=60`）的分支与 `bInsideHud` 字段，改 `AddToPlayerScreen(TaskList)`；`TutorialGuideWidget.cpp::EnsureForPlayer()` 的 `60` 改 `TaskList`；`FridgeHudMask.cpp::ModalHud::Update()` 新增跳过任务清单所在层的判断；`TutorialGuideWidget.h` 与 `PlayerMenuWidget.cpp` 注释同步。无 `.uasset`、配置表、关卡或蓝图改动。 | UBT 完整编译 `ShootEditor` 成功（含 `FridgeHudMask.cpp`，主 DLL 重新生成），重启编辑器后在 Kitchen_New PIE 按 Tab 截图确认窗口约占视口 `73% × 79%`、居中、左上任务清单可见、可关闭；今日菜单共用同一路径，编译通过，门口按 E 待人工确认。 |
