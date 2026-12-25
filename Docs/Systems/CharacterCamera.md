# 角色相机与俯视区域

`AShootCharacter` 用一根 `USpringArmComponent`（`CameraBoom`）在俯视（Topdown）与第三人称跟随之间平滑过渡。**`Use Topdown Camera`（`bUseTopDownCamera`）是俯视的总开关**：关闭后任何区域都保持第三人称；开启时由 `Auto Switch Camera By Area Volume`（`bAutoSwitchCameraByAreaVolume`）决定是否按关卡里的 `CameraAreaVolume` 自动切换。

| 入口 | 位置与职责 |
| --- | --- |
| `AShootCharacter` | [ShootCharacter.h](../../Source/Shoot/ShootCharacter.h)、[ShootCharacter.cpp](../../Source/Shoot/ShootCharacter.cpp)：`UpdateCameraAreaState` 判定区域并算有效状态，`UpdateCameraView` 每帧插值相机臂朝向与臂长，`DoLook` 控制俯仰输入。 |
| `BP_RobotCharacter` | `/Game/_Demo/Blueprints/Character/BP_RobotCharacter`，继承 C++ `AShootCharacter`，调参入口在 Class Defaults（`Shoot|Camera`、`Shoot|Camera|Area`）。 |
| `ACameraAreaVolume` | [CameraAreaVolume.h](../../Source/Shoot/Public/Camera/CameraAreaVolume.h)：关卡里摆放的体积，`bCameraAreaActive` 关掉后不参与检测，`IsLocationInside` 支持边界回差半径。 |
| 关卡体积 | `/Game/_BLOCKOUT/Kitchen_New` 中的 `CameraAreaVolume_1`，位置 `(240, 3700, 137)`、Yaw `90`、缩放 `(6.9, 10, 4)`、`bCameraAreaActive = true`。 |

## 功能与流程

1. `Tick` 每帧调用 `UpdateCameraView()`，先记录上一帧的有效俯视状态，再调用 `UpdateCameraAreaState()`。
2. `UpdateCameraAreaState()` 判定顺序：
   - `bUseTopDownCamera == false`：`bInsideCameraArea = false`、`bTopDownCameraActive = false`，直接返回，不查询体积。
   - `bAutoSwitchCameraByAreaVolume == false` 或世界为空：`bInsideCameraArea = false`、`bTopDownCameraActive = true`，即全局俯视。
   - 否则遍历所有 `ACameraAreaVolume`，取 `bCameraAreaActive` 且 `IsLocationInside(Location, ExtraRadius)` 的体积；已在区域内时 `ExtraRadius = CameraAreaHysteresis` 形成进出回差。`bTopDownCameraActive = bInsideCameraArea`。
3. `UpdateCameraView()` 按 `bTopDownCameraActive` 得到 `TargetAlpha`（1=俯视，0=第三人称），用 `CameraModeBlendSpeed` / `CameraModeExitBlendSpeed` 插值 `CameraViewAlpha`；`FQuat::Slerp` 在 `ControlRotation` 与 `TopDownRotation(TopDownPitch, 0, 0)` 之间插值朝向，臂长在 `ThirdPersonArmLength` 与 `TopDownArmLength` 之间按 `ArmLengthInterpSpeed` 插值。退出俯视时会把控制俯仰设为 `ThirdPersonEntryPitch`。
4. `bTopDownYawFollowsControl` 决定俯视朝向的 Yaw 是否跟随鼠标。`DoLook` 只在 `!bTopDownCameraActive` 时允许俯仰输入，俯视与进入过渡期间禁用。

## 可调整配置

以下均在 `BP_RobotCharacter` 的 Class Defaults；数值为 2026-12-25 在编辑器中读取的蓝图类默认值。C++ 类默认值分别为 `TopDownPitch=-62`、`ThirdPersonArmLength=650`，蓝图已覆盖。本系统暂无独立 DataTable，调参入口保持为蓝图类默认值。

| 字段 | 类默认值 | 单位、范围与规则 | 生效时机及缺值行为 |
| --- | --- | --- | --- |
| `Use Topdown Camera` (`bUseTopDownCamera`) | `true` | 俯视总开关。关→永远第三人称，区域自动切换不生效；开→由区域开关决定。 | 每帧读取；关闭时 `Top Down Arm Length` 等俯视参数仍可编辑但不生效。 |
| `Auto Switch Camera By Area Volume` (`bAutoSwitchCameraByAreaVolume`) | `true` | 关→视角完全由 `Use Topdown Camera` 控制（全局俯视或全局第三人称）。 | 每帧读取；关闭时不再查询体积。 |
| `Top Down Arm Length` | `950` | cm，`>=100`，仅 `bUseTopDownCamera` 为真时可编辑。 | 俯视时相机臂长目标值。 |
| `Top Down Pitch` | `-45` | 度，范围 `-89~-15`，负值向下看。 | 俯视朝向固定俯仰；`bTopDownYawFollowsControl` 只影响 Yaw。 |
| `Top Down Yaw Follows Control` | `true` | 关闭则俯视朝向固定世界 +X。 | 每帧参与 `TopDownRotation` 计算。 |
| `Third Person Arm Length` | `1000` | cm，`>=100`。 | 第三人称相机臂长目标值。 |
| `Third Person Entry Pitch` | `-45` | 度，`-89~0`。 | 退出俯视瞬间写入控制旋转的俯仰，避免纵向视角迟迟回不到鼠标方向。 |
| `Arm Length Interp Speed` | `6` | `>=0.1`；0 表示立即到位。 | 臂长过渡插值速度。 |
| `Camera Area Hysteresis` | `80` | cm，`>=0`，已在区域内时向外扩张的查询半径。 | 防止站在体积边界上视角反复闪跳。 |
| `Camera Mode Blend Speed` | `2.5` | `>=0.1`，进入俯视的混合速度。 | 越小过渡越慢越柔。 |
| `Camera Mode Exit Blend Speed` | `6` | `>=0.1`，退出俯视的混合速度，比进入快。 | 退出过渡期间 `DoLook` 仍禁用俯仰。 |
| `Rotation Picth` (`bRotationPicth`) | `true` | 是否允许纵向视角输入。 | 仅在非俯视时生效。 |

运行时只读调试字段：`bTopDownCameraActive`（当前是否真的俯视）、`bInsideCameraArea`（是否在任一启用的体积内）、`CameraViewAlpha`（0=第三人称，1=俯视）。

## 验证

| 检查 | 操作和预期 | 最近结果 |
| --- | --- | --- |
| 总开关生效 | 在 `BP_RobotCharacter` 类默认值取消 `Use Topdown Camera` 并保存，重开 PIE 进入餐厅区域，仍为第三人称。 | 2026-12-25 Live Coding 编译成功（UBT `Result: Succeeded`，生成 `UnrealEditor-Shoot.patch_0`）；随后启动的 PIE 会话未生成玩家 Pawn（找不到 `BP_RobotCharacter` 实例，蓝图报 `CallFunc_K2_GetPawn_ReturnValue` 空引用），运行时状态未能采样，实机仍待确认。注意排查时读到的类默认值 `bUseTopDownCamera` 仍是 `true`，若取消勾选改在未保存的编辑器状态或运行时实例，需保存到蓝图资产。 |
| 区域切换 | 保持总开关开启、`bAutoSwitchCameraByAreaVolume=true`，进出 `CameraAreaVolume_1` 应平滑切俯视 / 回第三人称。 | 代码路径已核对，待 PIE 实机验证。 |
| 关闭区域自动切换 | `bAutoSwitchCameraByAreaVolume=false`：总开关开→全局俯视，总开关关→全局第三人称。 | 代码路径已核对，待 PIE 实机验证。 |

## 修改记录

| 日期 | 改动与影响 | 配置或资产变更 | 验证结果 |
| --- | --- | --- | --- |
| 2026-12-25 | 补建系统说明，记录俯视/第三人称切换、区域体积判定与蓝图调参入口。 | 无资产改动；登记 `BP_RobotCharacter`、`ACameraAreaVolume` 与关卡 `CameraAreaVolume_1`。 | 查阅代码并在编辑器中只读核对了类默认值与体积属性。 |
| 2026-12-25 | 修复取消 `Use Topdown Camera` 后在餐厅区域仍是俯视：`UpdateCameraAreaState` 每帧执行 `bUseTopDownCamera = bInside`，把类默认值覆盖成区域判定结果，导致总开关无效。 | [ShootCharacter.h](../../Source/Shoot/ShootCharacter.h)：新增只读运行时状态 `bTopDownCameraActive`，`bUseTopDownCamera` 注释改为总开关；[ShootCharacter.cpp](../../Source/Shoot/ShootCharacter.cpp)：`UpdateCameraAreaState` 增加总开关关闭与区域自动切换关闭两条早退分支并写 `bTopDownCameraActive`（旧值 `bUseTopDownCamera = bInside`），`UpdateCameraView` 的 `bWasTopDown`/过渡判定/`TargetAlpha` 与 `DoLook` 的俯仰判定均由 `bUseTopDownCamera` 改为 `bTopDownCameraActive`。无资产或配置表改动。 | Live Coding 编译成功（`Result: Succeeded`，`UnrealEditor-Shoot.patch_0`）；PIE 会话中未生成玩家 Pawn，运行时状态未采样，实机验证待确认。 |
