"""优化当前打开的村庄关卡：光照/后处理 + 空地内容填充。

在已打开目标关卡的 UE 编辑器内运行（Tools > Execute Python Script，或 Python 控制台）：
    exec(open(r'E:/Unreal_Proj/UE_Test5_8/Content/Python/optimize_village_scene.py', encoding='utf-8').read())

特性：
  * 不写死地图路径，作用于编辑器当前 level。
  * 只新增 label 以 SOP_ 开头的 Actor；重跑前先清理这批 Actor，幂等且不触碰原有内容。
  * 自动从关卡已有 Actor 推断地面高度与内容区范围，按排斥采样避开建筑。
  * 项目使用 Lumen + 全动态光照（r.AllowStaticLighting=False），因此不做烘焙。
"""
import math
import random

import unreal

# ---------------- 配置 ----------------
SEED = 20261217
DRY_RUN = False                 # True = 只打印计划，不生成/不保存
SAVE_LEVEL = True               # False = 生成但不写盘（验证/预演用）
LABEL_PREFIX = 'SOP_'
FOLDER = 'SceneOptimize'
PACK = '/Game/Fantastic_Village_Pack/meshes'

ADJUST_EXISTING_LIGHTS = True    # 调整已有 主光/天光/雾/后处理
ADD_WARM_LIGHTS = True           # 给路灯、火盆配暖色点光

MAX_TREES = 62                  # 树/灌木/花草数量上限
MAX_PROPS = 58                  # 木箱、围栏、摊位等道具数量上限
MAX_WARM_LIGHTS = 12

MIN_DIST_FROM_EXISTING = 240.0  # cm，新物体与已有 Actor 的最小水平间距
MIN_DIST_BETWEEN_NEW = 165.0    # cm，新物体之间的最小水平间距
GROUND_Z_OVERRIDE = None        # 地面高度不确定时可直接填数值（cm）

E = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
L = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
A = unreal.EditorAssetLibrary
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

random.seed(SEED)


# ---------------- 资产表 ----------------
M = PACK
TREES = [M + '/environment/trees/SM_tree_0%d' % i for i in range(1, 5)]
TREES += [M + '/environment/trees/SM_tree_bush_01',
          M + '/environment/SM_ENV_TREE_village_LOD0']
BUSHES = [M + '/environment/plants/SM_bush_01',
          M + '/environment/plants/SM_bush_flower_01',
          M + '/environment/plants/SM_bush_flower_02']
GROUNDCOVER = [M + '/environment/plants/SM_flowers_01',
               M + '/environment/plants/SM_grass_01']
GROUNDCOVER += [M + '/props/natural/SM_PROP_stone_0%d' % i for i in range(1, 5)]
FENCES = [M + '/props/construction/SM_PROP_fence_v01_01',
          M + '/props/construction/SM_PROP_fence_v02_01',
          M + '/props/construction/SM_PROP_fence_v03_01']
CONTAINERS = [M + '/props/container/SM_PROP_barrel_0%d' % i for i in range(1, 9)]
CONTAINERS += [M + '/props/container/SM_PROP_box_0%d' % i for i in range(1, 6)]
CONTAINERS += [M + '/props/container/SM_PROP_crate_01',
               M + '/props/container/SM_PROP_basket_01',
               M + '/props/food/SM_PROP_sack_01',
               M + '/props/food/SM_PROP_sack_04']
HAY = [M + '/props/natural/SM_PROP_hay_0%d' % i for i in range(1, 7)]
LARGE_PROPS = [M + '/props/vehicles/SM_PROP_cart_01',
               M + '/props/vehicles/SM_PROP_cart_02',
               M + '/props/furniture/SM_PROP_bench_01',
               M + '/props/furniture/SM_PROP_table_01',
               M + '/props/deco/SM_PROP_well',
               M + '/props/construction/SM_PROP_market_v01_01',
               M + '/props/construction/SM_PROP_market_v02_01',
               M + '/props/construction/SM_PROP_market_v03_01']
SIGNS = [M + '/props/deco/SM_PROP_signpost_01',
         M + '/props/deco/SM_PROP_signpost_03',
         M + '/props/deco/SM_PROP_sign_01',
         M + '/props/deco/SM_PROP_flag_01',
         M + '/props/deco/SM_PROP_flag_04']
LIGHT_PROPS = [M + '/props/light/SM_PROP_streetlamp_v01_01',
               M + '/props/light/SM_PROP_streetlamp_v02_01',
               M + '/props/light/SM_PROP_brazier_01',
               M + '/props/light/SM_PROP_brazier_03',
               M + '/props/deco/SM_PROP_firepit']

# 按网格原始包围盒缩放到目标宽度（cm）
WIDTH = {
    'tree': (300.0, 520.0), 'bush': (120.0, 230.0), 'cover': (60.0, 150.0),
    'fence': (200.0, 260.0), 'container': (85.0, 160.0), 'hay': (110.0, 200.0),
    'large': (200.0, 330.0), 'sign': (110.0, 210.0), 'lamp': (110.0, 190.0),
}

# 大件需要更大的净空，避免树冠/车体压到已有建筑
EXTRA_CLEARANCE = {'tree': 400.0, 'large': 320.0, 'hay': 260.0}


# ---------------- 通用工具 ----------------
def vec(v):
    return unreal.Vector(*v)


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    return unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll)


def setp(obj, names, value):
    """跨版本安全设置属性：依次尝试多个候选名称。"""
    if obj is None:
        return False
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return True
        except Exception:
            pass
    return False


def getp(obj, names, default=None):
    if obj is None:
        return default
    for n in names:
        try:
            return obj.get_editor_property(n)
        except Exception:
            pass
    return default


def load_mesh(path):
    if not A.does_asset_exist(path):
        return None
    m = unreal.load_asset(path)
    return m if isinstance(m, unreal.StaticMesh) else None


def mesh_box(mesh):
    """返回 (min, max)，失败时用一个 100cm 立方体兜底。"""
    try:
        b = mesh.get_bounding_box()
        return b.min, b.max
    except Exception:
        return unreal.Vector(-50, -50, -50), unreal.Vector(50, 50, 50)


def xy(actor):
    p = actor.get_actor_location()
    return p.x, p.y


def bounds_of(actor):
    try:
        o, e = actor.get_actor_bounds(False)
        return o, e
    except Exception:
        return None, None


class Grid(object):
    """2D 空间哈希，用于排斥采样。"""

    def __init__(self, cell):
        self.cell = float(cell)
        self.buckets = {}

    def key(self, p):
        return int(math.floor(p[0] / self.cell)), int(math.floor(p[1] / self.cell))

    def insert(self, p):
        self.buckets.setdefault(self.key(p), []).append(p)

    def free(self, p, radius):
        k = self.key(p)
        r = int(math.ceil(radius / self.cell))
        r2 = radius * radius
        for i in range(k[0] - r, k[0] + r + 1):
            for j in range(k[1] - r, k[1] + r + 1):
                for q in self.buckets.get((i, j), ()):
                    if (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 < r2:
                        return False
        return True


def percentile(values, q):
    if not values:
        return 0.0
    s = sorted(values)
    return s[min(len(s) - 1, max(0, int(len(s) * q)))]


def vec4(r, g, b, a=1.0):
    """PostProcessSettings 的 FVector4 字段；不同版本可能未暴露。"""
    try:
        return unreal.Vector4(r, g, b, a)
    except Exception:
        return None


# ---------------- 场景分析 ----------------
def cleanup_previous():
    removed = 0
    for a in E.get_all_level_actors():
        try:
            if a.get_actor_label().startswith(LABEL_PREFIX):
                E.destroy_actor(a)
                removed += 1
        except Exception:
            pass
    return removed


def analyze(actors):
    """推断地面高度、内容区矩形、已有物体占位网格。"""
    occupied = Grid(400.0)
    xs, ys, bottoms, flat_tops = [], [], [], []

    for a in actors:
        if a.get_actor_label().startswith(LABEL_PREFIX):
            continue
        x, y = xy(a)
        o, e = bounds_of(a)
        if o is None:
            continue
        cls = a.get_class().get_name()
        # 天空/雾/后处理/灯光不参与占位与范围统计
        if any(k in cls for k in ('Light', 'Fog', 'Atmosphere', 'PostProcess', 'Sky')):
            continue
        span = max(e.x, e.y)
        # 超大地面平面不参与占位（否则整张图都被判定为已占用）
        if span < 60000:
            occupied.insert((x, y))
            xs.append(x)
            ys.append(y)
        bottoms.append(o.z - e.z)
        # 薄而大的平面 = 地面，取其顶面
        if e.z < 120 and span > 3000:
            flat_tops.append(o.z + e.z)

    if GROUND_Z_OVERRIDE is not None:
        ground_z = float(GROUND_Z_OVERRIDE)
    elif flat_tops:
        ground_z = percentile(flat_tops, 0.5)
    else:
        ground_z = percentile(bottoms, 0.15)

    # 5%~95% 分位裁剪掉离群点，再向外扩一点作为填充范围
    minx, maxx = percentile(xs, 0.04), percentile(xs, 0.96)
    miny, maxy = percentile(ys, 0.04), percentile(ys, 0.96)
    if maxx - minx < 3000:
        minx, maxx = minx - 1500, maxx + 1500
    if maxy - miny < 3000:
        miny, maxy = miny - 1500, maxy + 1500
    pad = 0.18
    dx, dy = (maxx - minx) * pad, (maxy - miny) * pad
    rect = (minx - dx, maxx + dx, miny - dy, maxy + dy)
    return ground_z, rect, occupied


def candidates(rect, occupied, step=300.0):
    """在内容区生成抖动网格候选点，按与已有物体的距离分类。"""
    minx, maxx, miny, maxy = rect
    pts = []
    x = minx
    while x <= maxx:
        y = miny
        while y <= maxy:
            p = (x + random.uniform(-0.32, 0.32) * step,
                 y + random.uniform(-0.32, 0.32) * step)
            if occupied.free(p, MIN_DIST_FROM_EXISTING):
                pts.append(p)
            y += step
        x += step
    random.shuffle(pts)
    return pts


def nearest_dist(p, occupied, max_r=2000.0):
    """到最近已有物体的距离近似值（按半径递增探测）。"""
    for r in (300.0, 550.0, 800.0, 1100.0, 1500.0, max_r):
        if not occupied.free(p, r):
            return r
    return max_r


# ---------------- 生成 ----------------
class Spawner(object):
    def __init__(self, ground_z, occupied):
        self.ground_z = ground_z
        self.occupied = occupied
        self.new_grid = Grid(400.0)
        self.counts = {}
        self.total = 0

    def _ok(self, p):
        return self.new_grid.free(p, MIN_DIST_BETWEEN_NEW)

    def _commit(self, p):
        self.new_grid.insert(p)
        self.occupied.insert(p)

    def prop(self, label, path, p, kind, yaw=None, scale_jitter=1.0,
             width_override=None):
        if DRY_RUN or not self._ok(p):
            return False
        clear = EXTRA_CLEARANCE.get(kind)
        if clear and not self.occupied.free(p, clear):
            return False
        mesh = load_mesh(path)
        if mesh is None:
            return False
        lo, hi = mesh_box(mesh)
        size_x, size_y = hi.x - lo.x, hi.y - lo.y
        w = (width_override if width_override is not None
             else random.uniform(*WIDTH[kind]) * scale_jitter)
        s = w / max(size_x, size_y, 1.0)
        z = self.ground_z - lo.z * s
        if yaw is None:
            yaw = random.uniform(0.0, 360.0)
        a = E.spawn_actor_from_class(unreal.StaticMeshActor,
                                     vec((p[0], p[1], z)), rot(yaw=yaw))
        if a is None:
            return False
        a.set_actor_label(LABEL_PREFIX + label)
        a.set_folder_path(FOLDER + '/Props')
        a.static_mesh_component.set_static_mesh(mesh)
        a.set_actor_scale3d(vec((s, s, s)))
        self._commit(p)
        self.counts[kind] = self.counts.get(kind, 0) + 1
        self.total += 1
        return True

    def point_light(self, label, p, z, intensity, radius):
        if DRY_RUN:
            return False
        a = E.spawn_actor_from_class(unreal.PointLight,
                                     vec((p[0], p[1], z)), rot())
        a.set_actor_label(LABEL_PREFIX + label)
        a.set_folder_path(FOLDER + '/Lights')
        c = a.get_component_by_class(unreal.PointLightComponent)
        setp(c, ['intensity'], intensity)
        setp(c, ['attenuation_radius'], radius)
        setp(c, ['cast_shadows'], False)
        setp(c, ['light_falloff_exponent'], 2.0)
        try:
            c.set_light_color(unreal.LinearColor(1.0, 0.62, 0.30, 1.0))
        except Exception:
            try:
                setp(c, ['light_color'], unreal.Color(255, 170, 90, 255))
            except Exception:
                pass
        self.total += 1
        return True


# ---------------- 光照与后处理 ----------------
def tune_lighting(actors):
    log = []
    sun = sky = fog = ppv = None
    sun_comp = sky_comp = None

    # 按"组件"找光源，而不是按 Actor 类名：天空球蓝图（BP_StylizedSkyShoot）
    # 自带 DirectionalLightComponent + SkyLightComponent，漏判会新建第二套主光，
    # 触发 "Multiple directional lights are competing" 警告并让画面过曝。
    for a in actors:
        if a.get_actor_label().startswith(LABEL_PREFIX):
            continue
        c = a.get_class().get_name()
        try:
            dcs = a.get_components_by_class(unreal.DirectionalLightComponent)
        except Exception:
            dcs = []
        try:
            scs = a.get_components_by_class(unreal.SkyLightComponent)
        except Exception:
            scs = []
        if sun is None and (dcs or 'DirectionalLight' in c):
            sun = a
            sun_comp = dcs[0] if dcs else a.get_component_by_class(unreal.DirectionalLightComponent)
        if sky is None and (scs or 'SkyLight' in c):
            sky = a
            sky_comp = scs[0] if scs else a.get_component_by_class(unreal.SkyLightComponent)
        if 'ExponentialHeightFog' in c and fog is None:
            fog = a
        if 'PostProcessVolume' in c and ppv is None:
            ppv = a

    if not ADJUST_EXISTING_LIGHTS:
        return log

    # 主光：仅在没有现成方向光时才新建并设低斜角；复用时不旋转宿主 Actor
    if sun is None:
        sun = E.spawn_actor_from_class(unreal.DirectionalLight, vec((0, 0, 3000)), rot())
        sun.set_actor_label(LABEL_PREFIX + 'Sun')
        sun.set_folder_path(FOLDER + '/Lighting')
        try:
            sun.set_actor_rotation(rot(pitch=-38.0, yaw=32.0, roll=0.0), False)
        except TypeError:
            sun.set_actor_rotation(rot(pitch=-38.0, yaw=32.0, roll=0.0))
        sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
        log.append('新建 DirectionalLight (pitch -38 / yaw 32)')
    else:
        log.append('复用已有方向光: %s' % sun.get_actor_label())
    c = sun_comp
    setp(c, ['intensity'], 4.5)
    setp(c, ['cast_shadows'], True)
    setp(c, ['indirect_lighting_intensity'], 1.25)
    setp(c, ['volumetric_scattering_intensity'], 1.0)
    setp(c, ['contact_shadow_length'], 0.05)
    setp(c, ['atmosphere_sun_light'], True)
    setp(c, ['shadow_resolution_scale'], 1.0)
    try:
        c.set_light_color(unreal.LinearColor(1.0, 0.91, 0.79, 1.0))
    except Exception:
        pass
    log.append('DirectionalLight: 4.5 lux, 暖白, 长阴影参数')

    # 天光：冷蓝补色，和暖主光形成冷暖对比
    if sky is None:
        sky = E.spawn_actor_from_class(unreal.SkyLight, vec((0, 0, 1500)), rot())
        sky.set_actor_label(LABEL_PREFIX + 'SkyLight')
        sky.set_folder_path(FOLDER + '/Lighting')
        sky_comp = sky.get_component_by_class(unreal.SkyLightComponent)
        log.append('新建 SkyLight')
    else:
        log.append('复用已有天光: %s' % sky.get_actor_label())
    sc = sky_comp
    setp(sc, ['intensity'], 1.25)
    try:
        sc.set_light_color(unreal.LinearColor(0.72, 0.83, 1.0, 1.0))
    except Exception:
        pass
    try:
        sc.recapture_sky()
    except Exception:
        pass
    log.append('SkyLight: 1.25, 冷蓝补光')

    # 轻雾：远景空气透视，不压近景对比
    if fog is None:
        fog = E.spawn_actor_from_class(unreal.ExponentialHeightFog, vec((0, 0, 0)), rot())
        fog.set_actor_label(LABEL_PREFIX + 'HeightFog')
        fog.set_folder_path(FOLDER + '/Lighting')
        log.append('新建 ExponentialHeightFog')
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    setp(fc, ['fog_density'], 0.0035)
    setp(fc, ['start_distance'], 1400.0)
    setp(fc, ['fog_height_falloff'], 0.2)
    setp(fc, ['fog_inscattering_color'], unreal.LinearColor(0.78, 0.84, 0.95, 1.0))
    log.append('HeightFog: density 0.0035, start 1400')

    # 后处理：轻微提饱和/对比 + AO + 固定曝光
    if ppv is None:
        ppv = E.spawn_actor_from_class(unreal.PostProcessVolume, vec((0, 0, 0)), rot())
        ppv.set_actor_label(LABEL_PREFIX + 'PostProcess')
        ppv.set_folder_path(FOLDER + '/Lighting')
        log.append('新建 PostProcessVolume')
    setp(ppv, ['unbound', 'b_unbound'], True)
    s = getp(ppv, ['settings'])
    if s is not None:
        overrides = [
            'ambient_occlusion_intensity', 'ambient_occlusion_radius',
            'bloom_intensity', 'color_saturation', 'color_contrast', 'color_gamma',
            'auto_exposure_min_brightness', 'auto_exposure_max_brightness',
            'white_temp', 'film_slope', 'film_toe',
        ]
        for name in overrides:
            for cand in ('override_' + name, 'b_override_' + name, 'bOverride_' + name):
                if setp(s, [cand], True):
                    break
        setp(s, ['ambient_occlusion_intensity'], 0.55)
        setp(s, ['ambient_occlusion_radius'], 180.0)
        setp(s, ['bloom_intensity'], 0.28)
        for name, value in (('color_saturation', (1.08, 1.06, 1.04, 1.0)),
                            ('color_contrast', (1.05, 1.05, 1.04, 1.0)),
                            ('color_gamma', (1.0, 1.0, 1.0, 1.0))):
            v = vec4(*value)
            if v is not None:
                setp(s, [name], v)
        setp(s, ['auto_exposure_min_brightness'], 1.0)
        setp(s, ['auto_exposure_max_brightness'], 1.0)
        setp(s, ['white_temp'], 6200.0)
        setp(ppv, ['settings'], s)
        log.append('PostProcess: AO 0.55 / Bloom 0.28 / Saturation 1.08 / 固定曝光')
    return log


# ---------------- 布局填充 ----------------
def build_layout(sp, rect, occupied, candidates_pts):
    minx, maxx, miny, maxy = rect

    # 按"离已有建筑的距离"把候选点分成三带
    empty, near, edge = [], [], []
    for p in candidates_pts:
        d = nearest_dist(p, occupied)
        border = min(p[0] - minx, maxx - p[0], p[1] - miny, maxy - p[1])
        if border < (maxx - minx) * 0.12:
            edge.append(p)
        if d >= 800.0:
            empty.append(p)
        elif d >= 400.0:
            near.append(p)
    random.shuffle(empty)
    random.shuffle(near)
    random.shuffle(edge)

    n = 0
    idx = 0
    pool = empty + edge + near
    # 1) 树、灌木、地被：优先空地，做疏密与大小变化
    while n < MAX_TREES and idx < len(pool):
        p = pool[idx]
        idx += 1
        r = random.random()
        if r < 0.42:
            path, kind = random.choice(TREES), 'tree'
        elif r < 0.72:
            path, kind = random.choice(BUSHES), 'bush'
        else:
            path, kind = random.choice(GROUNDCOVER), 'cover'
        if sp.prop('Tree%03d' % n, path, p, kind,
                   scale_jitter=random.uniform(0.85, 1.2)):
            n += 1

    # 2) 道具：优先建筑周边过渡带，形成"生活痕迹"
    props = (CONTAINERS * 2 + HAY + LARGE_PROPS + SIGNS)
    random.shuffle(props)
    n = 0
    idx = 0
    pool2 = near + empty + edge
    while n < MAX_PROPS and idx < len(pool2) and props:
        p = pool2[idx]
        idx += 1
        path = props[n % len(props)]
        kind = ('large' if path in LARGE_PROPS else
                'hay' if path in HAY else
                'sign' if path in SIGNS else 'container')
        if sp.prop('Prop%03d' % n, path, p, kind,
                   yaw=random.choice([0.0, 90.0, 180.0, 270.0]) + random.uniform(-14, 14)):
            n += 1

    # 3) 围栏：在空地上拉 2~3 段连续短线，界定田地/院落边界
    for fi in range(3):
        if not empty:
            break
        base = empty.pop()
        path = FENCES[fi % len(FENCES)]
        mesh = load_mesh(path)
        if mesh is None:
            continue
        lo, hi = mesh_box(mesh)
        seg = random.uniform(*WIDTH['fence'])   # 缩放后每段的水平长度
        axis = random.choice([(1.0, 0.0), (0.0, 1.0)])
        yaw = 0.0 if axis[0] else 90.0
        for k in range(random.randint(5, 9)):
            p = (base[0] + axis[0] * seg * k, base[1] + axis[1] * seg * k)
            sp.prop('Fence%d_%02d' % (fi, k), path, p, 'fence',
                    yaw=yaw, width_override=seg)

    # 4) 路灯/火盆 + 暖色点光：补暖色点缀与夜间可读性
    lights = 0
    idx = 0
    pool3 = near + edge
    while lights < MAX_WARM_LIGHTS and idx < len(pool3):
        p = pool3[idx]
        idx += 1
        path = random.choice(LIGHT_PROPS)
        if not sp.prop('Lamp%02d' % lights, path, p, 'lamp'):
            continue
        if ADD_WARM_LIGHTS:
            height = 230.0 if 'streetlamp' in path else 90.0
            sp.point_light('WarmLight%02d' % lights, p, sp.ground_z + height,
                           random.uniform(600.0, 1200.0), 550.0)
        lights += 1
    return len(empty), len(near), len(edge)


# ---------------- 主流程 ----------------
def main():
    print('=== optimize_village_scene ===')
    print('level:', WORLD.get_name() if WORLD else '<none>')
    removed = 0 if DRY_RUN else cleanup_previous()
    print('cleaned previous SOP_ actors:', removed)

    actors = E.get_all_level_actors()
    ground_z, rect, occupied = analyze(actors)
    print('ground_z=%.1f  rect=(%.0f, %.0f, %.0f, %.0f)  actors=%d'
          % (ground_z, rect[0], rect[1], rect[2], rect[3], len(actors)))

    pts = candidates(rect, occupied)
    print('free candidate points:', len(pts))

    if DRY_RUN:
        print('[light] skipped (DRY_RUN)')
    else:
        for line in tune_lighting(actors):
            print('[light] ' + line)

    sp = Spawner(ground_z, occupied)
    e, n, g = build_layout(sp, rect, occupied, pts)
    print('[layout] empty=%d near=%d edge=%d' % (e, n, g))
    print('[layout] spawned=%d  breakdown=%s' % (sp.total, sp.counts))

    if DRY_RUN:
        print('DRY_RUN: no changes saved')
        return
    if SAVE_LEVEL:
        try:
            ok = L.save_current_level()
            print('save_current_level:', ok)
        except Exception as ex:
            print('save failed (save manually):', ex)
    else:
        print('save skipped (SAVE_LEVEL=False)')
    print('=== done ===')


main()
