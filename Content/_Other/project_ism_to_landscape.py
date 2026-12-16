# -*- coding: utf-8 -*-
"""
把指定 Actor 上所有 InstancedStaticMeshComponent 的实例，按【网格几何最低点】贴到 Landscape 地形上。
- 用 Landscape.get_height_at_location 精确取地形高度，完全无视道具/自身碰撞（不像线trace会被挡住）。
- 只改实例世界 Z，不改 X/Y、旋转、缩放。
- 默认 DRY_RUN=True，只报告统计，不写入。确认无误后改成 False 再跑。

运行方式（任选其一）：
  1) 编辑器菜单 Output Log 控制台：切到 Python 页，粘贴本文件内容执行；
  2) 菜单 Edit > Editor Preferences 里启用 Python 后，用 Python 控制台 exec(open(path).read())；
  3) 或放到 ProjectContent/Python 里用编辑器脚本运行。
"""

import unreal

# ============ 配置 ============
DRY_RUN = True                      # True=只看统计不改动；确认后再设 False 执行
TARGET_ACTOR_LABELS = ["Wild_Orchard"]   # 要处理的 actor 标签（可多个）；也可用 TARGET_ACTOR_PATHS
# 若想按精确类名路径处理，填这里（优先级高于 label）：
TARGET_ACTOR_PATHS = []
# 排除这些网格名（子串匹配）的组件不动，比如把 Cube 当体积排除：
EXCLUDE_MESH_SUBSTR = ["Cube"]
# 贴地时相对地形的额外抬升（cm），0=网格最低点正好在地形上；正数往上抬一点避免穿地
GROUND_OFFSET = 0.0
# ==============================


def get_actors():
    world = unreal.EditorLevelLibrary.get_editor_world() if hasattr(unreal.EditorLevelLibrary, "get_editor_world") \
        else unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = []
    if TARGET_ACTOR_PATHS:
        for p in TARGET_ACTOR_PATHS:
            a = unreal.EditorAssetLibrary.load_blueprint_class(p) if False else None
        # 直接用路径找 actor 不方便，建议用 label；这里回退到 label
    find = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    wanted = []
    for a in find:
        try:
            lbl = a.get_actor_label()
        except Exception:
            continue
        if TARGET_ACTOR_LABELS and any(t.lower() in lbl.lower() for t in TARGET_ACTOR_LABELS):
            wanted.append(a)
    return world, wanted


def build_landscape_sampler(world):
    ls = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Landscape)
    if not ls:
        # Landscape 基类可能取不到，再试 LandscapeProxy
        ls = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LandscapeProxy)
    if not ls:
        raise RuntimeError("场景里找不到 Landscape / LandscapeProxy，无法精确取地形高度。")

    def terrain_z(x, y):
        best = None
        for land in ls:
            h = land.get_height_at_location(unreal.Vector(x, y, 0.0))
            # 不在该 landscape 覆盖范围时返回哨兵值（约 -1e6 ~ 1e6 之间为有效）
            if h is None or h < -1e5 or h > 1e5:
                continue
            if best is None or h > best:
                best = h
        return best

    return terrain_z


def component_mesh_minz(comp):
    """返回该 ISM 组件所用静态网格局部包围盒最低点 Z（未缩放）。"""
    sm = comp.get_editor_property("static_mesh")
    if sm is None:
        return 0.0, None
    bb = sm.get_bounds()  # FBoxSphereBounds, 局部空间
    return bb.origin.z - bb.box_extent.z, sm.get_name()


def run():
    world, actors = get_actors()
    terrain_z = build_landscape_sampler(world)

    total_inst = 0
    moved_inst = 0
    skipped_nomesh = 0
    no_terrain = 0
    deltas = []

    for a in actors:
        comps = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        for comp in comps:
            _, mesh_name = component_mesh_minz(comp)
            if mesh_name and any(e.lower() in mesh_name.lower() for e in EXCLUDE_MESH_SUBSTR):
                continue
            minz, _ = component_mesh_minz(comp)
            count = comp.get_instance_count()
            for i in range(count):
                total_inst += 1
                wt = comp.get_instance_transform(i, True)  # 世界空间
                loc = wt.translation
                tz = terrain_z(loc.x, loc.y)
                if tz is None:
                    no_terrain += 1
                    continue
                # 当前网格最低点世界高度（只考虑 Z 缩放 + 局部 minz，树多为纯 yaw 旋转，Z 轴不倾斜）
                scale_z = wt.scale3d.z
                cur_low = loc.z + scale_z * minz
                target_low = tz + GROUND_OFFSET
                new_z = loc.z + (target_low - cur_low)
                dd = target_low - cur_low
                deltas.append(dd)
                if not DRY_RUN:
                    new_tf = unreal.Transform(
                        rotation=wt.rotation,
                        translation=unreal.Vector(loc.x, loc.y, new_z),
                        scale3d=wt.scale3d,
                    )
                    comp.set_instance_transform(i, new_tf, True)  # world=True
                moved_inst += 1
            if not DRY_RUN:
                comp.mark_render_state_dirty()

    # 统计报告
    if deltas:
        ds = sorted(deltas)
        mn = ds[0]; mx = ds[-1]; med = ds[len(ds)//2]
        avg = sum(ds)/len(ds)
    else:
        mn = mx = med = avg = 0.0

    print("=" * 60)
    print("Wild_Orchard 实例贴地  DRY_RUN=%s" % DRY_RUN)
    print("命中 actor 数:", len(actors))
    print("实例总数(未排除):", total_inst)
    print("处理/移动:", moved_inst, " 无地形命中:", no_terrain, " 无网格跳过:", skipped_nomesh)
    print("落差 delta(cm)  min/中位/平均/max = %.1f / %.1f / %.1f / %.1f" % (mn, med, avg, mx))
    print("排除的网格:", EXCLUDE_MESH_SUBSTR)
    if DRY_RUN:
        print(">>> 这是预览。若中位数 delta 接近 0 且分布合理，把 DRY_RUN 改为 False 再执行。")
    else:
        print(">>> 已写入。请在编辑器里目视检查果园是否贴合地形。")
    print("=" * 60)
    return {"total": total_inst, "moved": moved_inst, "no_terrain": no_terrain,
            "min": mn, "median": med, "max": mx}


result = run()
