# 系统文档索引

AI 接手项目先读[项目 AI 工作说明](../../AGENTS.md)。新增系统时使用[系统文档模板](TEMPLATE.md)，并在下表登记。修改已有系统时，直接更新表内链接指向的说明。

| 系统 | 系统说明 | UE 调整入口 |
| --- | --- | --- |
| 新手引导 | [新手引导系统](../../新手引导系统.md)、[新手引导高亮配置](../../Content/_Demo/Data/Tutorial/新手引导高亮配置.md) | `/Game/_Demo/Data/Tutorial/DT_TutorialTasks`、`DT_TutorialSpotlights` |
| 顾客来访与排程 | [顾客来访与排程](GuestArrival.md) | `/Game/_Demo/Data/DT_GuestArrivalSchedule`、`/Game/_Demo/Data/DT_GuestProfiles` |
| 交互物件与食材 | [交互物件与食材](InteractableItems.md) | `/Game/_Demo/Data/Menu/DT_FoodID` |
| 营业节奏、订单与经营机制 | [营业忙乱机制配置](../../营业忙乱机制配置.md) | `/Game/_Demo/Data/Menu/DT_Menu`。其他入口见对应章节的实现状态与配置说明。 |

在 UE 内容浏览器搜索表名或按资产路径打开。先按系统说明找到对应行和字段，编辑并保存，再按文档里标注的时机验证。已存在但尚未登记的系统，在首次修改时补建说明并加入本表。
