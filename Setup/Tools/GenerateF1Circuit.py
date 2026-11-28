"""F1 스타일 서킷 씬 생성기.

중심선 제어점(미터)을 닫힌 Catmull-Rom 스플라인으로 잇고, 그 곡선을 따라
Cube 메시를 늘려 깐 도로, 연석, 그래블, 방호벽, 스타트 그리드, 관중석을 만든다.
AI 차가 따라갈 웨이포인트와 목표 속도표는 Lua 데이터 파일로 따로 낸다.

실행 (저장소 루트에서):
    python Setup/Tools/GenerateF1Circuit.py [--preview out.png]

출력:
    DefaultProject/Content/Scenes/F1Circuit.scene
    DefaultProject/Content/Scripts/Vehicle/F1TrackData.lua
좌표계는 엔진(언리얼)과 같다: X 앞, Y 오른쪽, Z 위, 단위 cm. 이 파일 안의 계산은 미터로 한다.
"""

import argparse
import json
import math
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SCENE_PATH = os.path.join(ROOT, "DefaultProject", "Content", "Scenes", "F1Circuit.scene")
TRACK_DATA_PATH = os.path.join(ROOT, "DefaultProject", "Content", "Scripts", "Vehicle", "F1TrackData.lua")

# ---------------------------------------------------------------------------
# 서킷 설계 (미터). 순서가 주행 방향이다. 시계 방향 (오른쪽 코너가 많다).
# 위에서 보면 X가 오른쪽, Y가 아래쪽이다.
# ---------------------------------------------------------------------------
CONTROL_POINTS = [
    # 메인 스트레이트 (동쪽으로)
    (-330, 0), (-100, 0), (150, 0), (330, 0),
    # T1: 강하게 브레이크를 밟는 오른쪽 90도
    (410, 8), (455, 50), (468, 120),
    # 남쪽으로 내려가는 짧은 직선과 시케인 (T2-T3)
    (470, 200), (452, 245), (488, 290), (474, 345),
    # T4: 빠른 오른쪽 스위퍼로 백 스트레이트에 진입
    (470, 440), (440, 515), (360, 555),
    # 백 스트레이트 (서쪽으로)
    (200, 568), (-50, 572), (-250, 568),
    # T5: 헤어핀 (북쪽으로 돌아선다)
    (-390, 555), (-455, 505), (-455, 435), (-405, 395),
    # T6-T7: 오른쪽, 그리고 인필드로 들어가는 왼쪽
    (-350, 340), (-300, 270), (-210, 250),
    # T8-T9: 인필드 S자
    (-120, 290), (-30, 330), (60, 310),
    # T10: 왼쪽으로 크게 돌아 북쪽, 다시 서쪽으로
    (120, 250), (120, 175), (60, 135),
    # 인필드 북쪽 직선 (서쪽으로)
    (-80, 120), (-230, 115),
    # T11-T12: 마지막 오른쪽 두 번으로 메인 스트레이트에 들어간다
    (-330, 100), (-395, 60), (-400, 15),
]

TRACK_WIDTH = 14.0          # 도로 폭
RUNOFF = 12.0               # 도로 가장자리에서 방호벽까지 (기본)
RUNOFF_CORNER = 26.0        # 급코너 바깥쪽 런오프 (그래블)
TIGHT_CURVATURE = 1.0 / 90  # 이보다 굽으면 급코너
KERB_CURVATURE = 1.0 / 140  # 이보다 굽으면 안쪽 연석
AI_COUNT = 1                # AI 차 수 (그리드 10칸 중 플레이어 다음 칸부터). RaceManager.lua의 CarNames와 맞춘다.
START_S = 360.0             # 스타트 라인 위치 (리샘플한 곡선의 시작점에서의 거리)

ROAD_TOP = 0.02   # m. 바닥 윗면(Z=0)보다 2cm 위
KERB_TOP = 0.045
LINE_TOP = 0.025
GRAVEL_TOP = 0.01

COLOR_ASPHALT = (0.11, 0.11, 0.12)
COLOR_GRASS = (0.20, 0.42, 0.16)
COLOR_GRAVEL = (0.62, 0.53, 0.38)
COLOR_KERB_RED = (0.80, 0.07, 0.06)
COLOR_KERB_WHITE = (0.92, 0.92, 0.92)
COLOR_WALL = (0.72, 0.72, 0.70)
COLOR_TECPRO = (0.10, 0.28, 0.75)
COLOR_LINE = (0.95, 0.95, 0.95)
COLOR_BLACK = (0.03, 0.03, 0.03)
START_LIGHT_OFF = (0.16, 0.03, 0.03)  # RaceManager.lua의 LightOff와 맞춘다


# ---------------------------------------------------------------------------
# 곡선
# ---------------------------------------------------------------------------
def catmull_rom_closed(points, samples_per_segment=60, alpha=0.5):
    """Centripetal Catmull-Rom. 날카로운 고리나 넘침이 덜 생긴다."""
    n = len(points)
    out = []
    for i in range(n):
        p0, p1, p2, p3 = (points[(i + k - 1) % n] for k in range(4))

        def tj(ti, a, b):
            return ti + max(math.dist(a, b), 1e-6) ** alpha

        t0 = 0.0
        t1 = tj(t0, p0, p1)
        t2 = tj(t1, p1, p2)
        t3 = tj(t2, p2, p3)
        for s in range(samples_per_segment):
            t = t1 + (t2 - t1) * s / samples_per_segment

            def lerp(a, b, ta, tb):
                wa = (tb - t) / (tb - ta)
                wb = (t - ta) / (tb - ta)
                return (a[0] * wa + b[0] * wb, a[1] * wa + b[1] * wb)

            a1 = lerp(p0, p1, t0, t1)
            a2 = lerp(p1, p2, t1, t2)
            a3 = lerp(p2, p3, t2, t3)
            b1 = lerp(a1, a2, t0, t2)
            b2 = lerp(a2, a3, t1, t3)
            out.append(lerp(b1, b2, t1, t2))
    return out


def resample_closed(poly, step):
    """닫힌 폴리라인을 일정 간격으로 다시 찍는다."""
    pts = poly + [poly[0]]
    total = sum(math.dist(pts[i], pts[i + 1]) for i in range(len(pts) - 1))
    count = int(round(total / step))
    step = total / count
    out = []
    seg = 0
    seg_start = 0.0
    seg_len = math.dist(pts[0], pts[1])
    for k in range(count):
        target = k * step
        while target > seg_start + seg_len:
            seg_start += seg_len
            seg += 1
            seg_len = math.dist(pts[seg], pts[seg + 1])
        u = (target - seg_start) / seg_len if seg_len > 0 else 0.0
        a, b = pts[seg], pts[seg + 1]
        out.append((a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u))
    return out, step


def wrap_angle(a):
    while a > math.pi:
        a -= 2 * math.pi
    while a < -math.pi:
        a += 2 * math.pi
    return a


class Track:
    def __init__(self, control_points, step=1.0):
        dense = catmull_rom_closed(control_points)
        pts, self.ds = resample_closed(dense, step)
        # START_S가 0이 되도록 돌린다.
        shift = int(round(START_S / self.ds)) % len(pts)
        self.p = pts[shift:] + pts[:shift]
        self.n = len(self.p)
        self.length = self.n * self.ds

        self.heading = []
        for i in range(self.n):
            a = self.p[(i - 1) % self.n]
            b = self.p[(i + 1) % self.n]
            self.heading.append(math.atan2(b[1] - a[1], b[0] - a[0]))
        # 곡률: 양수 = 오른쪽 코너 (heading이 커진다)
        raw = [wrap_angle(self.heading[(i + 1) % self.n] - self.heading[(i - 1) % self.n]) / (2 * self.ds)
               for i in range(self.n)]
        self.curv = self.smooth(raw, 6)

        self.grid = {}
        self.cell = 20.0
        for i, (x, y) in enumerate(self.p):
            self.grid.setdefault((int(x // self.cell), int(y // self.cell)), []).append(i)

    def smooth(self, values, half):
        n = len(values)
        return [sum(values[(i + k) % n] for k in range(-half, half + 1)) / (2 * half + 1) for i in range(n)]

    def idx(self, i):
        return i % self.n

    def at(self, i):
        return self.p[i % self.n]

    def normal(self, i):
        """오른쪽 방향 (heading + 90도)."""
        h = self.heading[i % self.n]
        return (-math.sin(h), math.cos(h))

    def offset(self, i, d):
        x, y = self.at(i)
        nx, ny = self.normal(i)
        return (x + nx * d, y + ny * d)

    def nearest_distance(self, q, radius=80.0):
        cx, cy = int(q[0] // self.cell), int(q[1] // self.cell)
        r = int(radius // self.cell) + 1
        best = float("inf")
        for gx in range(cx - r, cx + r + 1):
            for gy in range(cy - r, cy + r + 1):
                for i in self.grid.get((gx, gy), ()):
                    d = math.dist(q, self.p[i])
                    if d < best:
                        best = d
        return best

    def min_radius(self):
        return 1.0 / max(abs(c) for c in self.curv)

    def min_clearance(self, skip=150.0):
        """서로 다른 구간 중심선 사이의 가장 가까운 거리."""
        best = (float("inf"), 0, 0)
        skip_n = int(skip / self.ds)
        for i in range(0, self.n, 3):
            q = self.p[i]
            cx, cy = int(q[0] // self.cell), int(q[1] // self.cell)
            for gx in range(cx - 4, cx + 5):
                for gy in range(cy - 4, cy + 5):
                    for j in self.grid.get((gx, gy), ()):
                        di = min((i - j) % self.n, (j - i) % self.n)
                        if di < skip_n:
                            continue
                        d = math.dist(q, self.p[j])
                        if d < best[0]:
                            best = (d, i, j)
        return best


# ---------------------------------------------------------------------------
# 씬 JSON
# ---------------------------------------------------------------------------
CHANNELS = ["Camera", "Destructible", "GameTraceChannel1", "GameTraceChannel2", "GameTraceChannel3",
            "GameTraceChannel4", "Pawn", "PhysicsBody", "Vehicle", "Visibility", "WorldDynamic", "WorldStatic"]


def vec(x, y, z):
    return {"X": x, "Y": y, "Z": z}


def transform(loc_cm, yaw_deg=0.0, scale=(1, 1, 1), pitch=0.0, roll=0.0):
    return {
        "Location": vec(*loc_cm),
        "Rotation": {"Pitch": pitch, "Roll": roll, "Yaw": yaw_deg},
        "Scale": vec(*scale),
    }


def body_instance(collision=True, profile="Custom", object_type="ECC_WorldDynamic", mass=1.0, physmat=None,
                  simulate=True):
    return {
        "AngularDamping": 0.0,
        "CollisionEnabled": "QueryAndPhysics" if collision else "NoCollision",
        "CollisionProfileName": profile,
        "CollisionResponses": {c: "ECR_Block" for c in CHANNELS},
        "LinearDamping": 0.009999999776482582,
        "MassInKgOverride": mass,
        "ObjectType": object_type,
        "PhysMaterialOverride": {"Asset": physmat} if physmat else {},
        "PositionSolverIterationCount": 8,
        "VelocitySolverIterationCount": 1,
        "bEnableGravity": True,
        "bNotifyRigidBodyCollision": False,
        "bOverrideMass": True,
        "bSimulatePhysics": simulate,
    }


def material(color, shininess=32.0):
    return {
        "Base": "DefaultMaterial",
        "Instance": {
            "BaseColor": {"W": 1.0, "X": color[0], "Y": color[1], "Z": color[2]},
            "BlendState": "Opaque",
            "FlipNormalY": False,
            "PSOType": 0,
            "Properties": {},
            "SamplerState": "LinearClamp",
            "Shininess": shininess,
            "SpecularColor": vec(1.0, 1.0, 1.0),
            "Textures": ["WhiteTexture", "FlatNormalTexture"],
            "UVScrollSpeed": [0.0, 0.0],
        },
    }


def primitive_flags(cast_shadow=True, hidden_in_game=False, receive_shadow=True):
    return {
        "bAutoActivate": True,
        "bBlockComponent": False,
        "bCastShadow": cast_shadow,
        "bGenerateOverlapEvents": True,
        "bHiddenInGame": hidden_in_game,
        "bReceiveShadow": receive_shadow,
        "bReceivesDecals": True,
        "bUseDefaultCollision": False,
        "bVisible": True,
    }


def actor(cls, name, components, root):
    return {
        "Class": cls,
        "Components": components,
        "Name": name,
        "ParentActor": "",
        "ParentComponent": "",
        "Properties": {"ScriptPath": "", "bActorEnableCollision": True},
        "RootComponentName": root,
    }


class SceneBuilder:
    def __init__(self):
        self.actors = []
        self.names = {}

    def unique(self, base):
        k = self.names.get(base, 0)
        self.names[base] = k + 1
        return f"{base}_{k}"

    def box(self, base, center_m, yaw_rad, size_m, color, *, shininess=32.0, physmat=None, collision=True,
            cast_shadow=True, mesh="Cube", exact_name=False, pitch=0.0):
        """Cube(100cm)를 size_m 크기로 늘려 center_m(미터)에 둔다. yaw는 X축 기준 라디안."""
        name = base if exact_name else self.unique(base)
        props = {
            "BodyInstance": body_instance(collision=collision, physmat=physmat),
            "Mobility": "Static",
            "StaticMesh": mesh,
            "Transform": transform(
                (center_m[0] * 100.0, center_m[1] * 100.0, center_m[2] * 100.0),
                math.degrees(yaw_rad),
                (size_m[0], size_m[1], size_m[2]),
                pitch=pitch,
            ),
        }
        props.update(primitive_flags(cast_shadow=cast_shadow))
        comp = {
            "Class": "UStaticMeshComponent",
            "DefaultSubobjectName": "UStaticMeshComponent",
            "Name": "UStaticMeshComponent",
            "OverrideMaterials": [material(color, shininess)],
            "Parent": "",
            "Properties": props,
        }
        self.actors.append(actor("AStaticMeshActor", name, [comp], "UStaticMeshComponent"))

    def slab(self, base, center_xy, yaw, length, width, top, thickness, color, **kw):
        """윗면 높이(top)를 기준으로 얇은 판을 둔다."""
        self.box(base, (center_xy[0], center_xy[1], top - thickness / 2), yaw, (length, width, thickness), color,
                 **kw)

    def vehicle(self, name, loc_m, yaw_rad, script):
        chassis_props = {
            "BodyInstance": body_instance(profile="Vehicle", object_type="ECC_Vehicle", mass=1500.0),
            "BoxExtent": vec(225.0, 90.0, 40.0),
            "Mobility": "Movable",
            "Transform": transform((loc_m[0] * 100, loc_m[1] * 100, loc_m[2] * 100), math.degrees(yaw_rad)),
        }
        chassis_props.update(primitive_flags())
        comps = [
            {"Class": "UBoxComponent", "DefaultSubobjectName": "Chassis", "Name": "Chassis", "Parent": "",
             "Properties": chassis_props},
            {"Class": "UWheeledVehicleMovementComponent", "DefaultSubobjectName": "VehicleMovement",
             "Name": "VehicleMovement", "Parent": "", "Properties": {"bAutoActivate": True}},
            {"Class": "UScriptComponent", "DefaultSubobjectName": "", "Name": "ScriptComponent", "Parent": "",
             "Properties": {"ScriptPath": script, "bAutoActivate": True}},
        ]
        self.actors.append(actor("AWheeledVehicle", name, comps, "Chassis"))

    def script_actor(self, name, loc_m, yaw_rad, script):
        comps = [
            {"Class": "USceneComponent", "DefaultSubobjectName": "DefaultSceneRoot", "Name": "DefaultSceneRoot",
             "Parent": "",
             "Properties": {"Mobility": "Movable",
                            "Transform": transform((loc_m[0] * 100, loc_m[1] * 100, loc_m[2] * 100),
                                                   math.degrees(yaw_rad)),
                            "bAutoActivate": True, "bHiddenInGame": False, "bVisible": True}},
            {"Class": "UScriptComponent", "DefaultSubobjectName": "", "Name": "ScriptComponent", "Parent": "",
             "Properties": {"ScriptPath": script, "bAutoActivate": True}},
        ]
        self.actors.append(actor("AActor", name, comps, "DefaultSceneRoot"))

    def billboard(self, parent, icon):
        props = {
            "BodyInstance": body_instance(collision=False),
            "Mobility": "Movable",
            "Transform": transform((0, 0, 0)),
        }
        props.update(primitive_flags(cast_shadow=False, hidden_in_game=True, receive_shadow=False))
        return {
            "Class": "UBillboardComponent",
            "DefaultSubobjectName": "UBillboardComponent",
            "Material": {"Base": "BillboardMaterial", "Instance": dict(material((1, 1, 1))["Instance"],
                                                                       PSOType=12, Textures=[icon])},
            "Name": "UBillboardComponent",
            "Parent": parent,
            "Properties": props,
        }

    def lights(self, loc_cm):
        light_common = {"LightColor": 4294967295, "Mobility": "Movable", "ShadowBias": 0.5,
                        "ShadowResolutionScale": 1.0, "ShadowSharpen": 0.0, "ShadowSlopeBias": 0.5,
                        "bAutoActivate": True, "bCastShadows": True, "bHiddenInGame": False, "bVisible": True}
        sky = dict(light_common, Intensity=0.35, Transform=transform(loc_cm))
        self.actors.append(actor("AAmbientLightActor", "AAmbientLightActor_0", [
            {"Class": "UAmbientLightComponent", "DefaultSubobjectName": "USkyLightComponent",
             "Name": "USkyLightComponent", "Parent": "", "Properties": sky},
            self.billboard("USkyLightComponent", "Engine/Icons/Sky.png"),
        ], "USkyLightComponent"))

        sun = dict(light_common, AngularRadiusDegrees=0.75, CascadeDistributionExponent=2.6,
                   CascadeTransitionFraction=0.3, DynamicShadowCascades=4,
                   DynamicShadowDistanceMovableLight=30000.0, Intensity=0.75, ShadowDistanceFadeoutFraction=0.1,
                   Transform=transform(loc_cm, -51.79487228393555, pitch=17.3273868560791, roll=-20.726947784423828))
        arrow_props = {"BodyInstance": body_instance(collision=False), "Mobility": "Movable", "StaticMesh": "Arrow",
                       "Transform": transform((0, 0, 0), 0.0, (0.3, 0.3, 0.5), pitch=90.0)}
        arrow_props.update(primitive_flags(cast_shadow=False, hidden_in_game=True, receive_shadow=False))
        self.actors.append(actor("ADirectionalLightActor", "ADirectionalLightActor_0", [
            {"Class": "UDirectionalLightComponent", "DefaultSubobjectName": "UDirectionalLightComponent",
             "Name": "UDirectionalLightComponent", "Parent": "", "Properties": sun},
            self.billboard("UDirectionalLightComponent", "Engine/Icons/Directional.png"),
            {"Class": "UStaticMeshComponent", "DefaultSubobjectName": "UArrowComponent", "Name": "UArrowComponent",
             "OverrideMaterials": [{"Asset": "EditorArrowMaterial"}], "Parent": "UDirectionalLightComponent",
             "Properties": arrow_props},
        ], "UDirectionalLightComponent"))

    def write(self, path):
        scene = {"Version": 5, "World": {"PersistentLevel": {"Actors": self.actors}, "Properties": {}}}
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(scene, f, indent=4, sort_keys=True, ensure_ascii=False)
            f.write("\n")


# ---------------------------------------------------------------------------
# 서킷 조각
# ---------------------------------------------------------------------------
def adaptive_runs(track, max_len, max_turn_deg, valid=None):
    """곡선을 따라 [i0, i1] 구간들을 만든다. 직선은 길게, 코너는 짧게 끊는다."""
    max_turn = math.radians(max_turn_deg)
    max_n = int(max_len / track.ds)
    runs = []
    i = 0
    while i < track.n:
        if valid and not valid(i):
            i += 1
            continue
        j = i + 1
        while j - i < max_n and j < track.n:
            if abs(wrap_angle(track.heading[track.idx(j + 1)] - track.heading[i])) > max_turn:
                break
            if valid and not valid(j + 1):
                break
            j += 1
        runs.append((i, j))
        i = j
    return runs


def chord_box(builder, base, a, b, turn, width, top, thickness, color, overlap=0.3, **kw):
    """두 점 a, b 사이를 덮는 판. 코너 바깥쪽 틈을 메우려고 회전량만큼 길게 늘인다."""
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    yaw = math.atan2(b[1] - a[1], b[0] - a[0])
    length = math.dist(a, b) + width * math.tan(min(abs(turn), 1.0) / 2) + overlap
    builder.slab(base, (cx, cy), yaw, length, width, top, thickness, color, **kw)


def build_road(builder, track):
    for i0, i1 in adaptive_runs(track, 40.0, 6.0):
        turn = wrap_angle(track.heading[track.idx(i1)] - track.heading[i0])
        chord_box(builder, "Road", track.at(i0), track.at(i1), turn, TRACK_WIDTH, ROAD_TOP, 0.2, COLOR_ASPHALT,
                  shininess=8.0, cast_shadow=False)
        # 직선 구간에는 하얀 가장자리 선
        if abs(turn) < math.radians(1.5) and (i1 - i0) * track.ds > 8.0:
            for side in (-1, 1):
                d = side * (TRACK_WIDTH / 2 - 0.6)
                chord_box(builder, "EdgeLine", track.offset(i0, d), track.offset(i1, d), 0.0, 0.3, LINE_TOP, 0.05,
                          COLOR_LINE, overlap=0.0, collision=False, cast_shadow=False)


def build_kerbs(builder, track):
    """코너 안쪽(정점)과 급코너 바깥쪽 출구에 빨강/하양 연석."""
    block = 8.0
    step = int(block / track.ds)
    count = 0
    for i in range(0, track.n, step):
        k = track.curv[i]
        if abs(k) < KERB_CURVATURE:
            continue
        sides = [1 if k > 0 else -1]  # 안쪽 = 곡률 중심 쪽 (오른쪽 코너면 오른쪽)
        if abs(k) > TIGHT_CURVATURE:
            sides.append(-sides[0])
        for side in sides:
            d = side * (TRACK_WIDTH / 2 + 0.55)
            a = track.offset(i, d)
            b = track.offset(i + step, d)
            color = COLOR_KERB_RED if (i // step) % 2 == 0 else COLOR_KERB_WHITE
            turn = wrap_angle(track.heading[track.idx(i + step)] - track.heading[i])
            chord_box(builder, "Kerb", a, b, turn, 1.6, KERB_TOP, 0.1, color, overlap=0.05, cast_shadow=False)
            count += 1
    return count


def runoff_profile(track):
    """각 점, 각 쪽(-1 왼쪽, +1 오른쪽)의 런오프 폭. 급코너 바깥쪽은 넓힌다."""
    prof = {}
    for side in (-1, 1):
        raw = []
        for i in range(track.n):
            k = track.curv[i]
            outside = (k > 0 and side < 0) or (k < 0 and side > 0)
            raw.append(RUNOFF_CORNER if (outside and abs(k) > TIGHT_CURVATURE) else RUNOFF)
        # 앞뒤로 넓혀서 (코너 진입 전부터 출구 뒤까지) 부드럽게 잇는다.
        widened = [max(raw[(i + k) % track.n] for k in range(-40, 41)) for i in range(track.n)]
        prof[side] = track.smooth(widened, 15)
    return prof


def build_barriers(builder, track, runoff):
    """방호벽. 다른 구간 도로에 너무 가깝거나 안쪽 코너에서 접히는 곳은 건너뛴다."""
    count = 0
    for side in (-1, 1):
        def dist_at(i):
            return TRACK_WIDTH / 2 + runoff[side][track.idx(i)]

        def valid(i):
            d = dist_at(i)
            q = track.offset(i, side * d)
            return track.nearest_distance(q, radius=d + 20) > d - 0.8

        for i0, i1 in adaptive_runs(track, 60.0, 10.0, valid):
            if i1 - i0 < 2:
                continue
            a = track.offset(i0, side * dist_at(i0))
            b = track.offset(i1, side * dist_at(i1))
            turn = wrap_angle(track.heading[track.idx(i1)] - track.heading[i0])
            wide = runoff[side][i0] > RUNOFF + 4
            color = COLOR_TECPRO if wide else COLOR_WALL
            chord_box(builder, "Barrier", a, b, turn, 0.6, 1.0, 1.0, color, overlap=0.4)
            count += 1
    return count


def build_gravel(builder, track, runoff):
    """급코너 바깥쪽 그래블 트랩. 도로 가장자리 3m 뒤부터 방호벽 1m 앞까지."""
    count = 0
    for side in (-1, 1):
        def span(i):
            r = runoff[side][track.idx(i)]
            return TRACK_WIDTH / 2 + 3.0, TRACK_WIDTH / 2 + r - 1.0

        def valid(i):
            near, far = span(i)
            if runoff[side][track.idx(i)] < RUNOFF + 4.0:
                return False
            q = track.offset(i, side * far)
            return track.nearest_distance(q, radius=far + 20) > far - 0.8

        for i0, i1 in adaptive_runs(track, 30.0, 12.0, valid):
            if i1 - i0 < 2:
                continue
            near, far = span(i0)
            mid = side * (near + far) / 2
            turn = wrap_angle(track.heading[track.idx(i1)] - track.heading[i0])
            chord_box(builder, "Gravel", track.offset(i0, mid), track.offset(i1, mid), turn, far - near,
                      GRAVEL_TOP, 0.1, COLOR_GRAVEL, overlap=0.5, physmat="Physics/Gravel.physmat",
                      cast_shadow=False, shininess=4.0)
            count += 1
    return count


def build_start(builder, track):
    """체커 스타트 라인, 그리드 칸, 스타트 갠트리(신호등)."""
    h = track.heading[0]
    fx, fy = math.cos(h), math.sin(h)
    nx, ny = track.normal(0)
    x0, y0 = track.at(0)
    cells = 14
    cell = TRACK_WIDTH / cells
    for row in range(2):
        for c in range(cells):
            d = -TRACK_WIDTH / 2 + cell * (c + 0.5)
            along = (row - 0.5) * cell
            color = COLOR_LINE if (row + c) % 2 == 0 else COLOR_BLACK
            builder.slab("StartLine", (x0 + fx * along + nx * d, y0 + fy * along + ny * d), h, cell, cell,
                         LINE_TOP, 0.05, color, collision=False, cast_shadow=False)

    # 그리드: 좌우로 엇갈린 칸. 칸 앞쪽에 하얀 'ㄷ'자 표시.
    slots = []
    for k in range(10):
        back = 10.0 + k * 8.0
        lateral = -3.4 if k % 2 == 0 else 3.4
        i = -int(back / track.ds)
        px, py = track.offset(i, lateral)
        hk = track.heading[track.idx(i)]
        slots.append(((px, py), hk))
        fxk, fyk = math.cos(hk), math.sin(hk)
        nxk, nyk = -math.sin(hk), math.cos(hk)
        mx, my = px + fxk * 3.0, py + fyk * 3.0
        builder.slab("GridMark", (mx, my), hk, 0.25, 3.0, LINE_TOP, 0.05, COLOR_LINE, collision=False,
                     cast_shadow=False)
        for s in (-1, 1):
            builder.slab("GridMark", (mx - fxk * 0.9 + nxk * s * 1.4, my - fyk * 0.9 + nyk * s * 1.4), hk, 1.8,
                         0.2, LINE_TOP, 0.05, COLOR_LINE, collision=False, cast_shadow=False)

    # 갠트리: 도로 양옆 기둥과 위를 가로지르는 들보, 빨간 신호등 다섯 개
    span = TRACK_WIDTH / 2 + 2.5
    for s in (-1, 1):
        builder.box("Gantry", (x0 + nx * s * span, y0 + ny * s * span, 3.75), h, (0.8, 0.8, 7.5), COLOR_WALL)
    builder.box("Gantry", (x0, y0, 7.1), h, (0.8, span * 2 + 0.8, 0.9), (0.15, 0.15, 0.17), collision=False)
    # 신호등 판: 검은 판에 빨간 등 다섯 개. 등은 꺼진 색(어두운 빨강)으로 두고 RaceManager.lua가 켜고 끈다.
    builder.box("Gantry", (x0 - fx * 0.3, y0 - fy * 0.3, 5.9), h, (0.3, 8.6, 1.8), (0.04, 0.04, 0.05),
                collision=False)
    for k in range(5):
        d = (k - 2) * 1.6
        builder.box("StartLight", (x0 - fx * 0.5 + nx * d, y0 - fy * 0.5 + ny * d, 5.9), h, (0.2, 1.2, 1.2),
                    START_LIGHT_OFF, shininess=128.0, collision=False, cast_shadow=False)
    return slots


def build_stands(builder, track, runoff):
    """메인 스트레이트 왼쪽 관중석과 오른쪽 피트 건물."""
    h = track.heading[0]
    fx, fy = math.cos(h), math.sin(h)
    nx, ny = track.normal(0)
    x0, y0 = track.at(0)
    wall_left = TRACK_WIDTH / 2 + runoff[-1][0]
    wall_right = TRACK_WIDTH / 2 + runoff[1][0]

    seat_colors = [(0.85, 0.12, 0.10), (0.92, 0.92, 0.92), (0.10, 0.30, 0.80)]
    for block, center_along in enumerate((-110.0, 0.0, 110.0)):
        length = 95.0
        for row in range(6):
            d = -(wall_left + 5.0 + row * 2.2)
            top = 0.8 + row * 1.1
            cx = x0 + fx * center_along + nx * d
            cy = y0 + fy * center_along + ny * d
            builder.box("Grandstand", (cx, cy, top / 2), h, (length, 2.2, top), seat_colors[(block + row) % 3],
                        shininess=16.0)
        # 지붕과 기둥
        d_roof = -(wall_left + 5.0 + 2.5 * 2.2)
        rx, ry = x0 + fx * center_along + nx * d_roof, y0 + fy * center_along + ny * d_roof
        builder.box("GrandstandRoof", (rx, ry, 11.5), h, (length + 2, 15.0, 0.5), (0.9, 0.9, 0.92),
                    collision=False)
        for k in (-1, 0, 1):
            d_post = -(wall_left + 5.0 + 6 * 2.2 + 0.5)
            px = x0 + fx * (center_along + k * 45) + nx * d_post
            py = y0 + fy * (center_along + k * 45) + ny * d_post
            builder.box("GrandstandPost", (px, py, 5.75), h, (0.6, 0.6, 11.5), (0.3, 0.3, 0.32))

    # 피트 건물: 긴 2층 건물과 차고 문
    d_pit = wall_right + 9.0
    bx, by = x0 + fx * -20 + nx * d_pit, y0 + fy * -20 + ny * d_pit
    builder.box("PitBuilding", (bx, by, 4.0), h, (220.0, 12.0, 8.0), (0.82, 0.83, 0.86), shininess=16.0)
    builder.box("PitBuilding", (bx, by, 9.0), h, (220.0, 14.0, 2.0), (0.12, 0.12, 0.14))
    for k in range(18):
        along = -20 - 100 + k * 11.8 + 5
        gx = x0 + fx * along + nx * (d_pit - 6.05)
        gy = y0 + fy * along + ny * (d_pit - 6.05)
        builder.box("PitGarage", (gx, gy, 2.2), h, (8.0, 0.2, 4.4), (0.2, 0.22, 0.26), collision=False,
                    cast_shadow=False)


def build_scene(track):
    b = SceneBuilder()
    xs = [p[0] for p in track.p]
    ys = [p[1] for p in track.p]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    sx, sy = max(xs) - min(xs) + 300, max(ys) - min(ys) + 300
    # 바닥 = 잔디. 윗면이 Z=0이다.
    b.box("Ground", (cx, cy, -0.5), 0.0, (sx, sy, 1.0), COLOR_GRASS, shininess=4.0,
          physmat="Physics/Grass.physmat", cast_shadow=False, exact_name=True)

    runoff = runoff_profile(track)
    build_road(b, track)
    kerbs = build_kerbs(b, track)
    gravel = build_gravel(b, track, runoff)
    barriers = build_barriers(b, track, runoff)
    slots = build_start(b, track)
    build_stands(b, track, runoff)

    # 차: 폴 포지션은 플레이어, 나머지는 AI
    (px, py), ph = slots[0]
    b.vehicle("PlayerVehicle", (px, py, 1.0), ph, "Content/Scripts/Vehicle/PlayerDrive.lua")
    # 카운트다운, 랩 타이머, 순위, 결과창. 게임 값을 먼저 초기화해야 하므로 AI보다 앞에 둔다 (BeginPlay는 액터 순서).
    b.script_actor("RaceManager", (track.at(0)[0], track.at(0)[1], 1.0), track.heading[0],
                   "Content/Scripts/Vehicle/RaceManager.lua")
    # AI 차는 씬에 바로 둔다 (RaceManager가 AI_Car_n 이름으로 찾는다). 첫 Pawn이 플레이어가 되도록 플레이어 뒤에 둔다.
    for k in range(1, AI_COUNT + 1):
        (ax, ay), ah = slots[k]
        b.vehicle(f"AI_Car_{k}", (ax, ay, 1.0), ah, "Content/Scripts/Vehicle/RaceAI.lua")

    b.lights(tuple(x * 100 for x in (track.at(0)[0], track.at(0)[1] - 30, 15.0)))
    return b, {"kerbs": kerbs, "gravel": gravel, "barriers": barriers}


# ---------------------------------------------------------------------------
# AI 데이터
# ---------------------------------------------------------------------------
def speed_profile(track, lat_accel=11.0, brake_accel=9.0, accel=6.0, v_max=85.0):
    """곡률로 코너 한계 속도를 구하고, 앞뒤로 가속/감속 한계를 적용한다 (m/s)."""
    v = [min(v_max, math.sqrt(lat_accel / max(abs(k), 1e-5))) for k in track.curv]
    n = track.n
    for _ in range(2):  # 닫힌 곡선이라 두 바퀴 돈다
        for i in range(n - 1, -1, -1):  # 브레이크: 뒤에서 앞으로
            v[i] = min(v[i], math.sqrt(v[(i + 1) % n] ** 2 + 2 * brake_accel * track.ds))
        for i in range(n):  # 가속
            v[i] = min(v[i], math.sqrt(v[i - 1] ** 2 + 2 * accel * track.ds))
    return v


def write_track_data(track, path, spacing=5.0):
    v = speed_profile(track)
    step = max(1, int(round(spacing / track.ds)))
    lines = [
        "-- GenerateF1Circuit.py가 만든 파일이다. 직접 고치지 말고 생성기를 다시 돌린다.",
        "-- F1Circuit 중심선 웨이포인트 (cm, 주행 방향 순서)와 각 점의 목표 속도 (km/h).",
        "-- 첫 점이 스타트/피니시 라인이다.",
        "return {",
        f"    Length = {track.length * 100:.0f}, -- cm",
        f"    Width = {TRACK_WIDTH * 100:.0f}, -- cm",
        "    Points = {",
    ]
    for i in range(0, track.n, step):
        x, y = track.at(i)
        lines.append(f"        {{ {x * 100:.1f}, {y * 100:.1f}, {v[i] * 3.6:.0f} }},")
    lines += ["    },", "}", ""]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


# ---------------------------------------------------------------------------
# 미리보기
# ---------------------------------------------------------------------------
def write_preview(scene_builder, track, path):
    from PIL import Image, ImageDraw

    xs = [p[0] for p in track.p]
    ys = [p[1] for p in track.p]
    margin = 60
    scale = 1.6
    w = int((max(xs) - min(xs)) * scale) + 2 * margin
    hgt = int((max(ys) - min(ys)) * scale) + 2 * margin
    img = Image.new("RGB", (w, hgt), (50, 105, 40))
    draw = ImageDraw.Draw(img)

    def to_px(x, y):
        return ((x - min(xs)) * scale + margin, (y - min(ys)) * scale + margin)

    for a in scene_builder.actors:
        if a["Class"] != "AStaticMeshActor" or a["Name"] == "Ground":
            continue
        p = a["Components"][0]["Properties"]["Transform"]
        loc, rot, sc = p["Location"], p["Rotation"], p["Scale"]
        c = a["Components"][0]["OverrideMaterials"][0]["Instance"]["BaseColor"]
        yaw = math.radians(rot["Yaw"])
        hx, hy = sc["X"] / 2, sc["Y"] / 2
        ex, ey = math.cos(yaw), math.sin(yaw)
        px, py = -ey, ex
        cx, cy = loc["X"] / 100, loc["Y"] / 100
        corners = [to_px(cx + ex * sx * hx + px * sy * hy, cy + ey * sx * hx + py * sy * hy)
                   for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
        draw.polygon(corners, fill=(int(c["X"] * 255), int(c["Y"] * 255), int(c["Z"] * 255)))
    for a in scene_builder.actors:
        if a["Class"] in ("AWheeledVehicle", "AActor"):
            p = a["Components"][0]["Properties"]["Transform"]["Location"]
            x, y = to_px(p["X"] / 100, p["Y"] / 100)
            color = (255, 220, 0) if a["Class"] == "AWheeledVehicle" else (0, 220, 255)
            draw.ellipse((x - 3, y - 3, x + 3, y + 3), fill=color)
    img.save(path)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", help="위에서 본 PNG 미리보기 경로")
    parser.add_argument("--dry-run", action="store_true", help="파일을 쓰지 않고 통계만 출력")
    args = parser.parse_args()

    track = Track(CONTROL_POINTS)
    clearance, ci, cj = track.min_clearance()
    print(f"length {track.length:.0f} m, min radius {track.min_radius():.1f} m, "
          f"min clearance {clearance:.1f} m (s={ci * track.ds:.0f} / {cj * track.ds:.0f})")

    builder, stats = build_scene(track)
    print(f"actors {len(builder.actors)} ({stats})")
    v = speed_profile(track)
    print(f"AI ideal lap {sum(track.ds / x for x in v):.1f} s, top {max(v) * 3.6:.0f} km/h, "
          f"slowest corner {min(v) * 3.6:.0f} km/h")

    if args.preview:
        write_preview(builder, track, args.preview)
    if not args.dry_run:
        builder.write(SCENE_PATH)
        write_track_data(track, TRACK_DATA_PATH)
        print("wrote", os.path.relpath(SCENE_PATH, ROOT), "and", os.path.relpath(TRACK_DATA_PATH, ROOT))


if __name__ == "__main__":
    main()
