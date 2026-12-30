# 菜单窗口与 HUD 可见性

入口见[系统文档索引](README.md)。

当前更新：2026-12-29。

## 功能与流程

- **商人商城镜头**：在 `Kitchen_New` 靠近商人按 `E`，保留原本直开商城的流程。商城打开时，单本地玩家的镜头缓动到柜台前，把商人留在窗口右侧；关闭或切离商城页时缓动回到之前的视角。由商人打开的菜单切回商城页时会重新取景。从 `Tab` 或其它非商人入口打开菜单、以及本地分屏时，不切镜头。

- **Tab 统一界面**（`UPlayerMenuWidget`）：商城 / 小店成长簿 / 食材图鉴 / 食谱图鉴 / 角色五个页签，按 `Tab` 开关，`Esc`、左右方向键、两侧 ‹ › 与页签按钮切换页面。
- **今日菜单**（`UGateMenuWidget`）：靠近入口门牌按 `E` 打开，可上架 / 下架菜品、设主厨推荐、营业 / 打烊，`E` / `Esc` / 返回按钮关闭。
- 两者现在都显示成**屏幕居中的大窗口**：左右各留 `13%`、上下各留 `9%`，即 `74% × 82%`，接近参考的大面板，四周仍露出关卡画面和 HUD。窗口内继续用 `1600×900` 设计尺寸 + `ScaleToFit` 等比缩放。
- **任务列表永远在最上面**：`UTutorialGuideWidget`（左上角每日任务清单）与商城 / 菜单一样走 `AddToViewport`，挂 `EWidgetZOrder::TaskList = 3000`，高于所有菜单窗口（20/120/300）、菜谱册（300）与照片剧情（2000）。注意 `SGameLayerManager` 中 `Player(100)` 层永远在 `Viewport(200)` 层之下，因此旧版 `AddToPlayerScreen(3000)` 即使 ZOrder 更大也会被 `AddToViewport(20/120)` 的商城盖住；必须同层比较 ZOrder。菜单放大到 `74% × 82%` 后，左上清单即使与窗口边缘重叠也浮在窗口之上，不会被盖住；菜谱册 / 冰箱界面的 `ModalHud::Hide()` 逐控件折叠视口层时跳过清单，不再把它一起隐藏。清单为 `SelfHitTestInvisible`，不吞窗口内的点击。
- **打开界面时导航游标让位**：任务清单里的圆形导航游标 / 米数 / ▶ 方向箭头（`UTutorialGuideWidget::Waypoint`）属于 HUD，不应浮在窗口之上；`IsUIOpenForGuide()` 在界面接管输入（鼠标显示或 `ECommonInputMode::Menu`）时把它 `Collapsed`，只保留任务清单在最上层，关闭界面后自动恢复。菜谱册 / 冰箱界面的 `ModalHud` 也会连同游标一起折叠。
- 打开菜单时仍由各自控件切换 `FInputModeUIOnly` 并显示鼠标；关闭后由 `MenuNavigation::RestoreGameInput` 恢复游戏输入。键位、页签、菜品上架 / 营业等玩法逻辑均未改。
- 今日菜单此前会调用 `ModalHud::Hide()` 隐藏整个视口 HUD 层；现在不再隐藏，任务清单与订单卡片才会在窗口外显示。窗口之外没有遮罩或模糊，点击也不会被菜单空白处吞掉（根画布 `SelfHitTestInvisible`）。

## 实现与资源

| 类型 | 类名、路径或资产 | 职责与接入方式 |
| --- | --- | --- |
| C++ | [MenuNavigation.h](../../Source/Shoot/Private/UI/MenuNavigation.h)、[MenuNavigation.cpp](../../Source/Shoot/Private/UI/MenuNavigation.cpp) 的 `MenuNavigation::SetMenuWindow(UCanvasPanelSlot*)` | **唯一尺寸入口**：把铺满整屏的层改为居中窗口锚点 `(.13,.09,.87,.91)`；`Slot` 为空直接返回。 |
| C++ | [BaseLevelBP.h](../../Source/Shoot/Public/Game/BaseLevelBP.h) 的 `EWidgetZOrder` | `TaskList = 3000`，注释写明高于菜单 20/120/300、菜谱 300、照片剧情 2000，是「任务列表永远在最上面」的唯一层级常量。 |
| C++ | [HUDWidget.cpp](../../Source/Shoot/Private/UI/HUDWidget.cpp) `UHUDWidget::EnsureTutorialGuide()` | 清单独立 `AddToViewport(EWidgetZOrder::TaskList)`（旧：先并入 `WBP_HUD` 画布 `ZOrder=60`，后改 `AddToPlayerScreen(3000)`）；与商城 / 菜单同在 `Viewport` 层才能靠 ZOrder 压住窗口。生命周期仍由 `GTutorialGuides` 管理，分屏时 HUD 只有一份，清单也只显示一次。 |
| C++ | [TutorialGuideWidget.cpp](../../Source/Shoot/Private/UI/TutorialGuideWidget.cpp) `UTutorialGuideWidget::EnsureForPlayer()` | 独立挂载改为 `AddToViewport(EWidgetZOrder::TaskList)`；唯一实例仍由 `GSharedGuide` 保证。 |
| C++ | [TutorialGuideWidget.cpp](../../Source/Shoot/Private/UI/TutorialGuideWidget.cpp) `IsUIOpenForGuide()` / `NativeTick()` | 判断界面是否接管输入（`PC->bShowMouseCursor`、`UCommonUIActionRouterBase::GetActiveInputMode() == Menu`、`UShopGrowthWidget::IsOpenForPlayer`），为真时折叠 `Waypoint` 导航游标而不影响 `ChecklistSize`；关闭界面后下一帧恢复。 |
| C++ | [FridgeHudMask.cpp](../../Source/Shoot/Private/UI/FridgeHudMask.cpp) `ModalHud::Hide()` / `Update()` | 菜谱册 / 冰箱界面折叠视口层时改为逐控件折叠 `AddToViewport` 子控件并跳过清单，同时保留玩家层跳过清单的判断，保证清单不被这些界面隐藏，是「永远在最上面」的另一半。 |
| C++ | [PlayerMenuWidget.cpp](../../Source/Shoot/Private/UI/PlayerMenuWidget.cpp) `UPlayerMenuWidget::RebuildWidget()` | 统一界面外壳的 `ScreenFit`（页签条 / 箭头 / 关闭 / 提示 / 图鉴）与图鉴页纸背景 `GuidePaper` 都调用 `SetMenuWindow`。 |
| C++ | [ShopScreenWidget.cpp](../../Source/Shoot/Private/UI/ShopScreenWidget.cpp) `UShopScreenWidget::RebuildWidget()` | 商城页 `BackdropBlur`、`Veil`、`ScreenFit` 三层同尺寸窗口；`ApplyHostedChrome()` 只改显隐，不改锚点。 |
| C++ | [ShopGrowthWidget.cpp](../../Source/Shoot/Private/UI/ShopGrowthWidget.cpp) `UShopGrowthWidget::RebuildWidget()` | 成长簿页 `GrowthBackdropBlur`、`Backdrop`、`ScreenFit` 三层同尺寸窗口；纪念章提示 `StampPanel` 仍按屏幕左下角定位，不随窗口缩放。 |
| C++ | [GateCounter.cpp](../../Source/Shoot/Private/Machine/GateCounter.cpp) `UGateMenuWidget::RebuildWidget()` / `Open()` | 今日菜单纸背景与 `ScaleBox` 同尺寸窗口；`Open()` 删除 `HudMask = ModalHud::Hide(*this)`（旧值），`NativeDestruct()` 的空 `HudMask.Reset()` 保留但无副作用。 |
| 关卡或蓝图 | 无 | 纯 C++ UMG 布局，不需要在 `Kitchen_New` 或蓝图中接入；菜单窗口自身的 ZOrder 未改（今日菜单 300，统一界面外壳 120，托管页 20，HUD 0），任务清单单独占 3000。 |

## 可调整配置

- 商人入口沿用 `/Game/_Demo/Data/DT_NPCProfiles` 的 `Shopkeeper` 行与 `/Game/_Demo/Blueprints/NPC/BP_Shopkeeper` 的 `NPCProfile` 引用：`NPCType=Shopkeeper` 且目标页解析为商城时才提供商人取景目标。`InteractionMode` 不变；如改为先对话，则在进入商城时才开始镜头运动。无有效页面时沿用原有回退行为。
- 镜头表现由 `UPlayerMenuWidget::UpdateShopCamera()` 统一处理：进入、退出均为 `0.32` 秒三次缓动，目标水平视野 `53°`；以商人位置上方 `25 cm` 为取景点，从玩家所在的一侧横向偏转 `25°`，取水平 `550 cm`、高于取景点 `205 cm` 的机位。右侧留白的中心由 `MenuNavigation::MenuWindowRight=.87` 推导，不新增配置行或更改窗口尺寸。镜头只在有效本地玩家和商人都存在时启动；切走、关闭、控件销毁或交互对象失效时清理，若别的系统已接管视角则不强制抢回。

**没有 UE 配置表**：窗口尺寸与任务清单层级是界面布局常量，不是玩法数值，分别集中在 `MenuNavigation::SetMenuWindow()` 与 `EWidgetZOrder` 里。改一处即同步所有菜单窗口，避免各页面尺寸不一致。

| 入口 | 字段 | 默认值或当前值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- | --- |
| `MenuNavigation::SetMenuWindow()` | `FAnchors` 最小 X | `.13` | 视口宽度比例 `0~1`；左右对称才居中，改小时窗口变宽、左右留白变少。 | 各控件 `RebuildWidget()` 时写入 `UCanvasPanelSlot`；已创建的控件不会自动更新，需重开 PIE 或重建控件。 |
| 同上 | `FAnchors` 最小 Y | `.09` | 视口高度比例 `0~1`；上下对称才居中。 | 同上。 |
| 同上 | `FAnchors` 最大 X / 最大 Y | `.87` / `.91` | 与最小值的差即窗口宽高（当前 `74% × 82%`）。 | 同上；越界锚点由 UMG 按视口裁剪，不另做校验。 |
| 同上 | `SetOffsets(FMargin(0))`、`SetAlignment(0,0)`、`SetAutoSize(false)` | 固定 | 拉伸锚点下四边留白为 0，保证窗口严格贴合锚点矩形。 | 同上。 |
| `EWidgetZOrder`（`BaseLevelBP.h`） | `TaskList` | `3000` | 整数 ZOrder；必须大于所有可能覆盖清单的界面层（当前最大其它值 `2000`），且必须与菜单同为 `AddToViewport()`。 | `AddToViewport()` 时读取；用 `AddToPlayerScreen()` 会被 `Player(100)` 层整体压在 `Viewport(200)` 的菜单之下，ZOrder 再大也无效。 |

窗口内仍使用 `1600×900` 设计尺寸 + `UScaleBox(EStretch::ScaleToFit)` 等比缩放：内容按比例缩小并在窗口内居中，页签、卡片与按钮的相对位置不变。设计尺寸、字号、页签宽度等仍是各自 `RebuildWidget()` 里的 C++ 常量，未迁移到配置表。

判断"任务列表是否可见"的几何依据：每日任务清单在 `UTutorialGuideWidget` 的 `(30,204)`，宽度为 `clamp(视口宽 × .29, 220, 410)`；当前窗口左右各留 `13%`，在常见视口下清单会与窗口左边缘部分重叠。重叠处不再依赖留白，而由 `TaskList=3000` 保证清单浮在窗口之上；清单 `SelfHitTestInvisible`，不影响其下按钮点击。

## 交互蓝图

不适用：本次涉及的控件都是纯 C++ 构造的 `UCommonActivatableWidget` / `UUserWidget`，没有可打开的 WBP 子类，也没有生成类或类引用配置。

## 验证

- 商人镜头：在 `Kitchen_New` 到商人面前按 `E`，确认商城照常可操作、商人在窗口右侧，`Esc` / `Tab` / 关闭按钮返回原视角；再单独按 `Tab` 打开商城，确认视角不动。自动测试 `Shoot.Gameplay.ShopkeeperCamera` 覆盖镜头中间位置、重复打开、页签切换、过渡中关闭和 Tab 入口。

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 编译 | UBT 完整编译 `ShootEditor Win64 Development`，生成最终 `UnrealEditor-Shoot.dll`。 | 2026-12-25 UBT `Result: Succeeded`（含 `FridgeHudMask.cpp` 等 5 个 action），主 DLL 晚于全部改动源码；编辑器重启后加载。 |
| Tab 统一界面大小接近参考面板且居中 | 重开 PIE 后按 `Tab`，菜单应为居中大窗口，约占视口 `74% × 82%`，四周露出关卡画面；左上角每日任务文字仍可见；再按 `Tab` 可关闭。 | 2026-12-25 Kitchen_New PIE 截图实测：窗口约占视口 `73% × 79%`（与参考图约 `75% × 81%` 接近），页签 / 卡片在窗口内，窗口外左上任务文字与关卡画面可见；再按 `Tab` 正常关闭。 |
| 任务列表在最上层 | 菜单窗口放大后，左上每日任务清单与窗口重叠时仍显示在窗口之上；商人商城与 Tab 商城页打开时清单可见；菜谱册 / 冰箱界面打开时也不被 `ModalHud` 折叠。 | 2026-12-28 Kitchen_New PIE 实机确认：打开商城（`toggle_shop`）后清单浮在商城窗口之上；打开菜谱册时 `ModalHud` 逐控件折叠视口层仍跳过清单，清单可见；Live Coding 补丁成功。 |
| 打开界面时导航游标不浮在窗口上 | 无界面时导航圆圈 / 米数 / ▶ 可见；打开商城或 Tab 统一界面后游标消失、左上任务清单仍浮在最上层；关闭界面后游标恢复。 | 2026-12-28 Kitchen_New PIE 截图对比确认：无界面时游标可见，打开商城后游标隐藏、清单仍可见；`cl.exe` 与 Live Coding 均成功。 |
| 今日菜单非全屏且任务列表可见 | 在 Kitchen_New 走到入口门牌按 `E`，确认同样是居中大窗口、左上任务清单未被隐藏、`营业/打烊` 按钮与菜品卡片可点。 | 代码路径与 Tab 界面共用 `SetMenuWindow`，编译通过；**待人工在门口按 E 实机确认**。 |
| 关闭、异常与兼容 | 关闭菜单后恢复游戏输入；窗口外点击不被吞；托管页面切换页签时背景层尺寸一致。 | Tab 界面已验证关闭恢复；页签切换与今日菜单为待验证项。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-29 | 商人打开商城时增加研究交互风格的镜头运动；关闭或切离后返回原视角。旧行为：只开商城，不移动镜头。 | `ANPC::OpenNPCPage()` 传入商人；`UPlayerMenuWidget` 仅在商人打开的商城页管理临时镜头；`MenuNavigation::MenuWindowRight` 与窗口共用，尺寸不变。无 `.uasset`、配置表、存档或关卡资产改动。 | `ShootEditor Win64 Development` 完整编译成功；`Shoot.Gameplay.ShopkeeperCamera` 通过。`Kitchen_New` PIE 在商人面前调用 E 的交互入口，确认直开商城、启用临时镜头、商人出现在窗口右侧。 |
| 2026-12-25（首次） | 新增统一窗口尺寸入口，把「今日菜单」与「按 Tab 的菜单」从整屏界面改成居中窗口（旧 `.24,.10,.76,.90` = `52% × 80%`），并让今日菜单不再隐藏 HUD，保证任务列表可见；界面保持居中、玩法逻辑与键位不变。 | `MenuNavigation.h/.cpp` 新增 `SetMenuWindow()`；`PlayerMenuWidget.cpp`(2 处)、`ShopScreenWidget.cpp`(3 处)、`ShopGrowthWidget.cpp`(3 处)、`GateCounter.cpp`(2 处) 的全屏锚点改为调用该函数；`UGateMenuWidget::Open()` 删除 `ModalHud::Hide(*this)` 并移除 `UI/ModalHudMask.h` 引用。无 `.uasset`、配置表、关卡或蓝图改动。 | Live Coding 成功（`patch_1`）；PIE 中 Tab 界面截图确认居中非全屏、任务文字可见、可关闭。 |
| 2026-12-25 | 按参考面板把两个菜单界面放大到接近全屏的大窗口（旧 `52% × 80%` → 新 `74% × 82%`），并把每日任务清单独立挂到最上层，实现「任务列表永远在最上面」（含菜谱册 / 冰箱界面不再折叠清单）。 | `SetMenuWindow()` 锚点 `.24,.10,.76,.90` → `.13,.09,.87,.91`；`BaseLevelBP.h` 的 `EWidgetZOrder` 新增 `TaskList=3000`；`HUDWidget.cpp::EnsureTutorialGuide()` 删除并入 `WBP_HUD` 画布（`ZOrder=60`）的分支与 `bInsideHud` 字段，改 `AddToPlayerScreen(TaskList)`；`TutorialGuideWidget.cpp::EnsureForPlayer()` 的 `60` 改 `TaskList`；`FridgeHudMask.cpp::ModalHud::Update()` 新增跳过任务清单所在层的判断；`TutorialGuideWidget.h` 与 `PlayerMenuWidget.cpp` 注释同步。无 `.uasset`、配置表、关卡或蓝图改动。 | UBT 完整编译 `ShootEditor` 成功（含 `FridgeHudMask.cpp`，主 DLL 重新生成），重启编辑器后在 Kitchen_New PIE 按 Tab 截图确认窗口约占视口 `73% × 79%`、居中、左上任务清单可见、可关闭；今日菜单共用同一路径，编译通过，门口按 E 待人工确认。 |
| 2026-12-28（本次） | 修复打开界面时导航游标（`Waypoint` 圆圈 / 米数 / ▶）浮在窗口上方：游标与清单同在 `AddToViewport(TaskList=3000)`，旧条件只检查 `UShopGrowthWidget::IsOpenForPlayer`，其它界面打开时仍显示。改为统一判断界面是否接管输入，为真时只折叠游标、保留清单。 | `TutorialGuideWidget.cpp` 新增 `IsUIOpenForGuide()`（检查 `PC->bShowMouseCursor`、`UCommonUIActionRouterBase::GetActiveInputMode() == Menu`、`UShopGrowthWidget::IsOpenForPlayer`），`NativeTick()` 隐藏条件改用该函数；同步更新 `MenuWindows.md`、`新手引导系统.md`。无 `.uasset`、配置表、关卡或蓝图改动。 | `cl.exe` 单文件编译通过、Live Coding 补丁成功；Kitchen_New PIE 截图对比确认无界面游标可见、商城打开时游标隐藏且清单仍在最上层。磁盘主 DLL 仍需关闭编辑器后完整编译。 |
| 2026-12-28 | 修复打开商城（`UShopScreenWidget` / Tab 商城页）时任务列表仍被商城盖住：旧 `AddToPlayerScreen(TaskList=3000)` 落在 `SGameLayerManager` 的 `Player(100)` 层，永远低于商城 `AddToViewport(20/120)` 所在的 `Viewport(200)` 层，ZOrder 再大也无效。改为与商城同为 `AddToViewport(TaskList=3000)`，并让 `ModalHud` 逐控件折叠视口层时跳过清单（需同时跳过 `AddToViewport` 的 `SConstraintCanvas` 外壳）。 | `HUDWidget.cpp::EnsureTutorialGuide()`、`TutorialGuideWidget.cpp::EnsureForPlayer()` 的 `AddToPlayerScreen(TaskList)` → `AddToViewport(TaskList)`；`FridgeHudMask.cpp` 新增 `FindGuideSlate()` / `GetViewportOverlay()` / `IsGuideViewportChild()`，`MaskSharedViewport()` 由整体折叠 `ViewportOverlayWidget` 改为逐子控件折叠并跳过清单及其 `SConstraintCanvas`，`ModalHud::Update()` 同步处理运行中新增的视口控件；同步更新 `MenuWindows.md` 与 `新手引导系统.md`。无 `.uasset`、配置表、关卡或蓝图改动。 | 三处改动文件单独 `cl.exe` 编译通过，Live Coding 两次补丁成功；Kitchen_New PIE 截图确认商城和菜谱册打开时左上清单均可见。UBT 完整链接因编辑器 Live Coding 激活被拒，磁盘主 DLL 仍为旧版，需关闭编辑器后完整编译，或保留当前已应用补丁的编辑器进程。 |
