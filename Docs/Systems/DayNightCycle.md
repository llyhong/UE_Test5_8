# 昼夜与天空光照

经营时钟由 `UTimeSystem` 推进，天空视觉由 `UStylizedSkyBridge` 接管 `BP_StylizedSkyShoot` 的昼夜 Timeline 采样。**昼夜开关的唯一编辑入口是 `BP_TimeSystem` 类默认值里的 `Always Daylight`**：勾选时天空/太阳/雾固定在上午；取消勾选时按经营时钟平滑走过日落与夜晚。打烊后无论开关如何都会强制切到深夜视觉，玩家点「进入下一天」后恢复。

| 入口 | 位置与职责 |
| --- | --- |
| `UTimeSystem` | [BusinessTime.h](../../Source/Shoot/Public/Game/BusinessTime.h)、[BusinessTime.cpp](../../Source/Shoot/Private/Game/BusinessTime.cpp)：经营时钟、`GetVisualHour()`、`UpdateSun()`、`bNightVisualsForced`。由 `UBusinessSimulation::Init` 按 `TimeSystemClass` 创建对象。 |
| `BP_TimeSystem` | `/Game/_Demo/Blueprints/Level/BP_TimeSystem`，继承 C++ `UTimeSystem`，调参入口在 Class Defaults。 |
| `UStylizedSkyBridge` | [StylizedSkyBridge.cpp](../../Source/Shoot/Private/Environment/StylizedSkyBridge.cpp) 的 `InitializeVisuals`、`UpdateVisuals`：禁用天空 Actor 的 Tick 与 Timeline，每帧按经营时钟算出 `VisualSkyTime`，调用天空蓝图的 `Set Time(New Time)` 采样昼夜曲线，再叠加天气倍率。 |
| 天空 Actor | `/Game/_BLOCKOUT/Kitchen_New` 中的 `BP_StylizedSkyShoot`（`BP_StylizedSkyShoot_C_UAID_00FF4B16706F431203_1221901631`），含 `StylizedSkyBridge` 组件。 |
| 夜晚灯饰 | 桥接的 `UpdateVillageNightLighting`：`Current Time of Day >= Day Length` 时打开带 `VillageNightLight` 标签的灯光和带 `VillageNightPostProcess` 标签的后处理体积。 |

`GetCurrentHour()` 由 `DayProgress` 映射到 `DayStartHour~DayEndHour`（8~22 时），因此一整个营业日只覆盖 8:00~22:00；`OpenHour` 把开门时的时钟拨到 14:00，到 `CloseHour` 21:00 打烊。白天段为 `SunriseHour~SunsetHour`（6~18 时），所以取消常亮白天后实际能看到下午→日落→入夜的变化，不会循环到次日清晨。

## 可调整配置

以下均在 `BP_TimeSystem` 的 Class Defaults（分类 `Shoot|Time`、`Shoot|Time|Sun`、`Shoot|Time|Lighting`）；数值为 2026-12-25 在编辑器中读取的蓝图类默认值。本系统暂无独立 DataTable，调参入口保持为蓝图类默认值。

| 字段 | 类默认值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- |
| `Always Daylight` (`bAlwaysDaylight`) | `false` | 昼夜总开关。关→天空跟随经营时钟；开→固定采样上午。 | 桥接每帧读取；关闭时 `FireflyAreaVolume`、`GetVisualHour()` 也会按真实小时判断。 |
| `Always Daylight Time Of Day` (`AlwaysDaylightTimeOfDay`) | `0.35` | `0~1`，`0`=日出、`1`=日落；约上午十点。 | 仅常亮白天时生效：`VisualSkyTime = Day Length * 该值`。 |
| `Day Start Hour` / `Day End Hour` | `8` / `22` | 小时，`0~24`。决定 `GetCurrentHour()` 的映射区间。 | 经营时钟与昼夜视觉共用；区间非法时昼夜变化会失真。 |
| `Sunrise Hour` / `Sunset Hour` | `6` / `18` | 小时，白天段长度需 `>0` 且 `<24`。 | `DayHours = SunsetHour - SunriseHour`；`<=0` 或 `>=24` 时 `UpdateVisuals` 直接返回，天空保持上一帧。 |
| `Open Hour` / `Close Hour` | `14` / `21` | 小时。开门瞬间把 `DayProgress` 拨到 `OpenHour`。 | `OpenHour` 必须落在 `[DayStartHour, DayEndHour)` 且小于 `CloseHour`，否则开门失败并输出 `[TimeSystem] Invalid opening hour` 警告。 |
| `Real Seconds Per Day` | `193.84616` | 真实秒/游戏日，越小走时越快。 | 决定昼夜变化的实际速度。 |
| `Drive Sun` (`bDriveSun`) | `true` | 桥接是否计算 `VisualSkyTime` 并调用 `Set Time`。 | 关闭时天空停在上一帧，不再随经营时钟变化。 |
| `Stabilize Business Lighting` (`bStabilizeBusinessLighting`) | `true` | 营业/收尾期间冻结天气对光照的过渡，避免雨雾闪跳。 | 只影响天气光照倍率，不影响时间与太阳。 |

天空蓝图 `BP_StylizedSkyShoot` 的 `Day Length`（`600`）、`Night Length`（`480`）是昼夜 Timeline 的采样长度，不是真实秒；两者 `<=0` 时 `UpdateVisuals` 直接返回。其 `DayCycleEnabled?` 在旧实现中曾作为昼夜开关，现已不再作为编辑入口，改动它不会改变昼夜行为；请在 `BP_TimeSystem` 上调整 `Always Daylight`。

## 功能与流程

1. 桥接 `InitializeVisuals` 校验天空组件和 `Set Time(New Time)` 接口，读取 `Current Time of Day` 初值，关闭天空 Actor 的 Tick 并停止所有 Timeline。
2. 每帧 `TickComponent` 从 `UBaseGameInstance::businessSimulation->TimeSystem` 取时钟，调用 `UpdateVisuals`。
3. `bAlwaysDaylight = false` 时：`HourSinceSunrise = Fmod(GetCurrentHour - SunriseHour + 24, 24)`；白天段 `VisualSkyTime = HourSinceSunrise / DayHours * Day Length`，夜晚段 `VisualSkyTime = Day Length + (HourSinceSunrise - DayHours) / (24 - DayHours) * Night Length`。
4. `bAlwaysDaylight = true` 时：若 `IsNightVisualsForced()` 为真（打烊），`VisualSkyTime = Day Length + Night Length * 0.5`；否则固定 `Day Length * AlwaysDaylightTimeOfDay`。
5. 调用 `Set Time(New Time)` 写入 `Current Time of Day` 采样太阳角度、天光与天空材质，随后再次停止被 Day/Night Event 重启的 Timeline；天气倍率叠加在采样结果之上。
6. `Current Time of Day >= Day Length` 判定入夜，切换村庄灯饰与夜间后处理。

`DayCycleEnabled?`、`Freeze All Time?` 等天空蓝图自有状态机已被桥接停用，不应通过它们调昼夜。

## 验证

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 开关生效 | 在 `/Game/_Demo/Blueprints/Level/BP_TimeSystem` 类默认值取消 `Always Daylight` 并保存，重开 PIE 开门，下午→日落→入夜天空、太阳角度与夜灯依次变化。 | 2026-12-25 编辑器只读核对 CDO `bAlwaysDaylight=false`、天空 `DayCycleEnabled?=false`；修复后 PIE 中天空 `Current Time of Day` 稳定为 `100`，等于经营时钟 8:00 的昼夜映射 `(8-6)/12*600`，而旧常亮白天逻辑会固定在 `600*0.35=210`，证明开关已生效。该 PIE 会话 `bAutoOpenBusiness=0` 且开门前冻结时钟（日志 `[BaseLevelBP] ... 当前小时=8.00`），开门后 14:00→22:00 的日落入夜动线待实机确认。 |
| 关闭分支 | 重新勾选 `Always Daylight`，天空固定上午；打烊后仍强制深夜。 | 待 PIE 验证。 |
| 缺配置 | `Day Length` / `Night Length` 非正或 `SunriseHour>=SunsetHour`：天空保持上一帧、不崩溃。 | 代码路径已核对，未实机注入坏值。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-25 | 补建系统说明，记录昼夜开关、经营时钟映射与天空桥接流程。 | 无资产改动；登记 `BP_TimeSystem`、`BP_StylizedSkyShoot` 与 `UStylizedSkyBridge` 的接入方式。 | 查阅代码并在编辑器中只读核对了类默认值。 |
| 2026-12-25 | 修复取消 `Always Daylight` 后仍不出现昼夜变化：桥接 `TickComponent` 每帧用 `!DayCycleEnabled?` 覆盖 `Time.bAlwaysDaylight`，`UpdateVisuals` 也只认天空蓝图的 `DayCycleEnabled?`，导致 `BP_TimeSystem` 的开关无效、天空永远停在上午。 | [StylizedSkyBridge.cpp](../../Source/Shoot/Private/Environment/StylizedSkyBridge.cpp)：删除 `Time.bAlwaysDaylight = !ReadBool(...)` 覆盖（旧值 `!DayCycleEnabled?`，新值改为只读 `BP_TimeSystem` 的类默认值）；`bDayCycleEnabled` 由 `ReadBool(Owner, "DayCycleEnabled?")` 改为 `!Time.bAlwaysDaylight`；删除不再使用的 `ReadBool` helper。`TickComponent` 的 `Time` 改为 `const UTimeSystem&`。无资产或配置表改动。 | Live Coding 编译成功（UBT `Result: Succeeded`，生成 `UnrealEditor-Shoot.patch_0`）；`Shoot.Environment.VillageNightLighting` 回归测试通过。PIE 只读核对天空 `Current Time of Day=100`（经营时钟 8:00 的昼夜映射值），旧逻辑应为 `210`，确认 `Always Daylight` 已生效；开门后的日落入夜动线待实机验证。 |
