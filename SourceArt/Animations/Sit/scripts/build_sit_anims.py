"""
Genera las animaciones de sentarse del Manny a partir del FBX exportado de Unreal.

Uso:
  blender --background --factory-startup --python build_sit_anims.py -- <Manny_Idle_Sit.fbx> <carpeta_salida>

Entrada: FBX con MM_Idle (frames UE 0-29) y MM_Sit_Idle (frames UE 30-39) horneados sobre el Manny.
Salida (en carpeta_salida):
  Manny_Sit.blend   -> escena con las tres acciones, para revisar/retocar a mano
  Manny_Sit.fbx     -> Manny + acciones MM_Sit_Down, MM_Stand_Up, MM_Sit_Idle_Relaxed (para importar en UE)
  stand_offset.txt  -> distancia (cm) entre la pelvis de pie al empezar y la del asiento

Convenciones (espacio del armature, tras aplicar escala): metros, Z arriba, el personaje mira a -Y.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

argv = sys.argv[sys.argv.index("--") + 1:]
FBX_IN = argv[0]
OUT_DIR = argv[1]
os.makedirs(OUT_DIR, exist_ok=True)

FPS = 30
CM = 0.01  # las constantes de diseno estan en cm


# ----------------------------------------------------------------------------------------------
# Utilidades
# ----------------------------------------------------------------------------------------------
def clamp01(x):
    return max(0.0, min(1.0, x))


def smooth(a, b, t):
    """smootherstep entre a y b."""
    x = clamp01((t - a) / (b - a)) if b > a else (1.0 if t >= b else 0.0)
    return x * x * x * (x * (x * 6 - 15) + 10)


def keyed(keys, t):
    """Curva por claves (t, valor) con transicion suave entre claves consecutivas."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            return v0 + (v1 - v0) * smooth(t0, t1, t)
    return keys[-1][1]


def bump(t, center, width):
    return math.exp(-((t - center) / width) ** 2)


def update():
    bpy.context.view_layer.update()


# ----------------------------------------------------------------------------------------------
# Importar y preparar el rig (escala 1, en el origen, sin empties)
# ----------------------------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = FPS
scene.render.fps_base = 1.0
bpy.ops.import_scene.fbx(filepath=FBX_IN, use_anim=True)

arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
mesh = next(o for o in bpy.data.objects if o.type == "MESH" and o.name.endswith("LOD0"))
for o in list(bpy.data.objects):
    if o.type == "MESH" and o is not mesh:
        bpy.data.objects.remove(o, do_unlink=True)

order = sorted(arm.pose.bones, key=lambda pb: len(pb.parent_recursive))
for pb in arm.pose.bones:
    pb.rotation_mode = "QUATERNION"


def capture_visual(frame):
    scene.frame_set(frame)
    update()
    return {pb.name: pb.matrix.copy() for pb in arm.pose.bones}


# Poses originales en espacio armature (cm). Frame 1 de Blender = frame 0 de UE.
POSE_IDLE_CM = capture_visual(1)
POSE_SIT_CM = capture_visual(36)

# Quitar animacion y jerarquia de empties; aplicar escala para trabajar en metros con escala 1.
arm.animation_data_clear()
world_arm = arm.matrix_world.copy()
world_mesh = mesh.matrix_world.copy()
arm.parent = None
mesh.parent = None
arm.matrix_world = world_arm
mesh.matrix_world = world_mesh
for o in list(bpy.data.objects):
    if o.type == "EMPTY":
        bpy.data.objects.remove(o, do_unlink=True)
# Al origen (el actor estaba a -50 m de altura en UE)
arm.location = (0.0, 0.0, 0.0)
mesh.location = (0.0, 0.0, 0.0)
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
mesh.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
mesh.parent = arm
mesh.matrix_parent_inverse = arm.matrix_world.inverted()
for mod in mesh.modifiers:
    if mod.type == "ARMATURE":
        mod.object = arm
update()

S = 1.0 / 100.0  # cm -> m en espacio armature


def to_m(pose_cm):
    out = {}
    for k, m in pose_cm.items():
        m = m.copy()
        m.translation = m.translation * S
        out[k] = m
    return out


POSE_IDLE = to_m(POSE_IDLE_CM)
POSE_SIT0 = to_m(POSE_SIT_CM)


def basis_from_visual(vis):
    """Matrices basis (locales) a partir de matrices visuales en espacio armature."""
    out = {}
    for pb in order:
        b = pb.bone
        if b.parent:
            rest_rel = b.parent.matrix_local.inverted() @ b.matrix_local
            out[pb.name] = rest_rel.inverted() @ vis[b.parent.name].inverted() @ vis[pb.name]
        else:
            out[pb.name] = b.matrix_local.inverted() @ vis[pb.name]
    return out


def apply_basis(basis):
    for pb in arm.pose.bones:
        pb.matrix_basis = basis[pb.name]
    update()


def read_visual():
    update()
    return {pb.name: pb.matrix.copy() for pb in arm.pose.bones}


def rotate_world(name, axis, deg, pivot=None):
    """Rota un hueso en espacio armature alrededor de su cabeza (o de pivot)."""
    pb = arm.pose.bones[name]
    m = pb.matrix.copy()
    p = m.translation.copy() if pivot is None else pivot
    r = Matrix.Translation(p) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-p)
    pb.matrix = r @ m
    update()


def translate_world(name, pos):
    pb = arm.pose.bones[name]
    m = pb.matrix.copy()
    m.translation = pos
    pb.matrix = m
    update()


X = Vector((1, 0, 0))
Z = Vector((0, 0, 1))
FORWARD = Vector((0, -1, 0))


def rotate_world_q(name, q, pivot):
    pb = arm.pose.bones[name]
    r = Matrix.Translation(pivot) @ q.to_matrix().to_4x4() @ Matrix.Translation(-pivot)
    pb.matrix = r @ pb.matrix.copy()
    update()


def two_bone_ik(upper, lower, end, target, pole_hint=None, end_rot=None):
    """
    IK analitico de dos huesos sobre las articulaciones reales (cabezas de los huesos): las colas
    del rig importado de UE no coinciden con la siguiente articulacion, asi que no se usa el IK de Blender.
    El codo/rodilla queda en el plano que forma con la pose actual (o con pole_hint).
    """
    pu, pl, pe = (arm.pose.bones[n] for n in (upper, lower, end))
    a = pu.head.copy()
    b = pl.head.copy()
    c = pe.head.copy()
    l1 = (b - a).length
    l2 = (c - b).length
    axis = target - a
    dist = max(1e-6, min(axis.length, (l1 + l2) * 0.9995, ))
    dist = max(dist, abs(l1 - l2) + 1e-4)
    axis_n = axis.normalized()
    hint = (b - a) if pole_hint is None else pole_hint
    perp = hint - axis_n * hint.dot(axis_n)
    if perp.length < 1e-6:
        perp = FORWARD - axis_n * FORWARD.dot(axis_n)
    perp.normalize()
    cos_a = (l1 * l1 + dist * dist - l2 * l2) / (2 * l1 * dist)
    cos_a = max(-1.0, min(1.0, cos_a))
    knee_new = a + axis_n * (l1 * cos_a) + perp * (l1 * math.sqrt(max(0.0, 1 - cos_a * cos_a)))
    # hueso superior: llevar la articulacion media a knee_new
    rotate_world_q(upper, (b - a).rotation_difference(knee_new - a), a)
    # hueso inferior: llevar el extremo al objetivo
    b2 = pl.head.copy()
    c2 = pe.head.copy()
    tgt = a + axis_n * dist
    rotate_world_q(lower, (c2 - b2).rotation_difference(tgt - b2), b2)
    if end_rot is not None:
        m = Matrix.LocRotScale(pe.head.copy(), end_rot, Vector((1, 1, 1)))
        pe.matrix = m
        update()


# ----------------------------------------------------------------------------------------------
# Grupos de huesos
# ----------------------------------------------------------------------------------------------
def group_of(name):
    if name.startswith(("thigh", "calf", "foot", "ball")):
        return "legs"
    if name.startswith(("clavicle", "upperarm", "lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb")):
        return "arms"
    if name.startswith(("spine", "neck", "head")):
        return "trunk"
    return "body"  # pelvis, ik_*, interaction, center_of_mass


# ----------------------------------------------------------------------------------------------
# 1) Pose sentada mejorada: algo encorvado, cabeza nivelada, manos sobre los muslos
# ----------------------------------------------------------------------------------------------
apply_basis(basis_from_visual(POSE_SIT0))

# Ligera cifosis al sentarse (relajado) y cabeza compensando para mirar al frente.
for name, deg in (("spine_01", 2.0), ("spine_02", 3.0), ("spine_03", 3.0), ("spine_04", 2.0)):
    rotate_world(name, X, deg)
rotate_world("neck_01", X, 3.0)
rotate_world("head", X, -9.0)
# Hombros algo caidos hacia delante
for side, s in (("l", 1), ("r", -1)):
    rotate_world("clavicle_" + side, Vector((0, 0, 1)), 4.0 * s)

# Manos sobre los muslos con IK de brazo (codo hacia fuera y algo atras)
arm_targets = {}
for side, out_sign in (("l", 1.0), ("r", -1.0)):
    hip = arm.pose.bones["thigh_" + side].head.copy()
    knee = arm.pose.bones["calf_" + side].head.copy()
    on_thigh = hip.lerp(knee, 0.58)
    wrist = on_thigh + Vector((2.0 * out_sign * CM, 4.0 * CM, 11.0 * CM))  # encima de la superficie del muslo
    shoulder = arm.pose.bones["upperarm_" + side].head.copy()
    hint = Vector((1.0 * out_sign, 0.7, -0.1))
    two_bone_ik("upperarm_" + side, "lowerarm_" + side, "hand_" + side, wrist, pole_hint=hint)
    arm_targets[side] = (wrist, knee)
    print("ARM_IK", side, "wrist_err_cm", round((arm.pose.bones["hand_" + side].head - wrist).length * 100, 2))


def palm_axis(side):
    """Eje local de la mano que apunta al cuerpo en la pose de pie (la palma)."""
    m = POSE_IDLE["hand_" + side]
    inward = Vector((-1.0, 0, 0)) if side == "l" else Vector((1.0, 0, 0))
    best = None
    for k in (0, 2):
        col = m.col[k].xyz.normalized()
        for sgn in (1.0, -1.0):
            d = (col * sgn).dot(inward)
            if best is None or d > best[0]:
                best = (d, k, sgn)
    return best[1], best[2]


for side in ("l", "r"):
    wrist, knee = arm_targets[side]
    pb = arm.pose.bones["hand_" + side]
    y = (knee - pb.head)
    y.z = 0.0
    y = (y.normalized() + Vector((0, 0, -0.35))).normalized()
    down = Vector((0, 0, -1))
    p = (down - y * down.dot(y)).normalized()
    k, sgn = palm_axis(side)
    if k == 0:
        xcol = p * sgn
        zcol = xcol.cross(y)
    else:
        zcol = p * sgn
        xcol = y.cross(zcol)
    m = Matrix((xcol, y, zcol)).transposed().to_4x4()
    m.translation = pb.head.copy()
    pb.matrix = m
    update()

POSE_SIT = read_visual()
SIT_BASIS = basis_from_visual(POSE_SIT)
IDLE_BASIS = basis_from_visual(POSE_IDLE)
apply_basis(SIT_BASIS)

# Desplazamiento de inicio: de pie, con el centro de los pies donde quedaran sentado.
def feet_center(pose):
    return (pose["foot_l"].translation + pose["foot_r"].translation) * 0.5


D = feet_center(POSE_SIT) - feet_center(POSE_IDLE)
D.z = 0.0
STAND_OFFSET_CM = (POSE_IDLE["pelvis"].translation + D - POSE_SIT["pelvis"].translation)
STAND_OFFSET_CM.z = 0.0
print("STAND_OFFSET_CM", round(STAND_OFFSET_CM.length * 100.0, 1), "dir", tuple(round(v, 3) for v in STAND_OFFSET_CM.normalized()))
with open(os.path.join(OUT_DIR, "stand_offset.txt"), "w") as fh:
    fh.write(f"{STAND_OFFSET_CM.length * 100.0:.1f}\n")




# ----------------------------------------------------------------------------------------------
# Generador de transiciones (de pie <-> sentado) con pies plantados por IK analitico
# ----------------------------------------------------------------------------------------------
def shifted(m, d):
    m = m.copy()
    m.translation = m.translation + d
    return m


def blend_basis(a, b, w):
    la, ra, sa = a.decompose()
    lb, rb, sb = b.decompose()
    if ra.dot(rb) < 0:
        rb = -rb
    return Matrix.LocRotScale(la.lerp(lb, w), ra.slerp(rb, w), sa.lerp(sb, w))


def plant_feet(foot_mats):
    for s in ("l", "r"):
        loc, rot, _ = foot_mats[s].decompose()
        two_bone_ik("thigh_" + s, "calf_" + s, "foot_" + s, loc, end_rot=rot)


def build_transition(params):
    """
    params:
      frames, from_basis, to_basis, pelvis_from, pelvis_to, foot_from{side:M}, foot_to{side:M},
      w(group, t), pelvis_h(t), pelvis_v(t), pelvis_extra(t) (cm z), lean(t) (grados),
      head_extra(t) (grados), reach(t) (grados), foot_step{side:(t0, t1, elevacion_cm)}
    Devuelve una lista (por frame) de dicts hueso -> matriz visual.
    """
    frames = params["frames"]
    out = []
    for f in range(frames + 1):
        t = f / frames
        basis = {}
        for pb in arm.pose.bones:
            w = params["w"](group_of(pb.name), t)
            basis[pb.name] = blend_basis(params["from_basis"][pb.name], params["to_basis"][pb.name], w)
        apply_basis(basis)

        # Pelvis: horizontal y vertical con tiempos distintos (la cadera va atras antes de bajar)
        p0, p1 = params["pelvis_from"], params["pelvis_to"]
        h, v = params["pelvis_h"](t), params["pelvis_v"](t)
        pos = Vector((p0.x + (p1.x - p0.x) * h, p0.y + (p1.y - p0.y) * h, p0.z + (p1.z - p0.z) * v))
        pos.z += params["pelvis_extra"](t) * CM
        translate_world("pelvis", pos)

        # Bisagra de cadera + tronco; cuello y cabeza compensan para no mirar al suelo
        lean = params["lean"](t)
        if abs(lean) > 1e-4:
            rotate_world("pelvis", X, lean * 0.35)
            for name, share in (("spine_01", 0.25), ("spine_02", 0.2), ("spine_03", 0.12), ("spine_04", 0.08)):
                rotate_world(name, X, lean * share)
            rotate_world("neck_01", X, -lean * 0.25)
            rotate_world("head", X, -lean * 0.3)
        he = params["head_extra"](t)
        if abs(he) > 1e-4:
            rotate_world("head", X, he)
        reach = params["reach"](t)
        if abs(reach) > 1e-4:
            for s in ("l", "r"):
                rotate_world("upperarm_" + s, X, -reach)

        # Pies plantados, con un pequeno paso para recolocarlos
        feet = {}
        for s in ("l", "r"):
            t0, t1, lift = params["foot_step"][s]
            k = smooth(t0, t1, t)
            la, ra, _ = params["foot_from"][s].decompose()
            lb, rb, _ = params["foot_to"][s].decompose()
            if ra.dot(rb) < 0:
                rb = -rb
            loc = la.lerp(lb, k)
            if t0 < t < t1:
                loc.z += lift * CM * math.sin(math.pi * (t - t0) / (t1 - t0))
            feet[s] = Matrix.LocRotScale(loc, ra.slerp(rb, k), Vector((1, 1, 1)))
        plant_feet(feet)
        out.append(read_visual())
    return out


def write_action(name, frames_vis):
    """Convierte matrices visuales a basis y las escribe como accion nueva."""
    act = bpy.data.actions.new(name)
    arm.animation_data_create()
    arm.animation_data.action = act
    for f, vis in enumerate(frames_vis):
        basis = basis_from_visual(vis)
        for pb in arm.pose.bones:
            pb.matrix_basis = basis[pb.name]
            pb.keyframe_insert("location", frame=f, group=pb.name)
            pb.keyframe_insert("rotation_quaternion", frame=f, group=pb.name)
            pb.keyframe_insert("scale", frame=f, group=pb.name)
    act.use_fake_user = True
    act.use_frame_range = True
    act.frame_start = 0
    act.frame_end = len(frames_vis) - 1
    # Desasignar: si la accion sigue puesta, Blender la reevalua encima de la pose al generar la siguiente.
    arm.animation_data.action = None
    update()
    print("ACTION", name, "frames", len(frames_vis))
    return act


IDLE_START = {k: shifted(m, D) for k, m in POSE_IDLE.items()}
IDLE_START_BASIS = basis_from_visual(IDLE_START)
FEET_IDLE = {s: IDLE_START["foot_" + s] for s in ("l", "r")}
FEET_SIT = {s: POSE_SIT["foot_" + s] for s in ("l", "r")}


# ---- MM_Sit_Down (1.8 s) ----
def w_down(group, t):
    if group == "arms":
        return smooth(0.30, 0.95, t)
    if group == "trunk":
        return smooth(0.20, 0.90, t)
    if group == "legs":
        return smooth(0.10, 0.80, t)
    return smooth(0.12, 0.85, t)


sit_down = build_transition({
    "frames": 54,
    "from_basis": IDLE_START_BASIS, "to_basis": SIT_BASIS,
    "pelvis_from": IDLE_START["pelvis"].translation, "pelvis_to": POSE_SIT["pelvis"].translation,
    "foot_from": FEET_IDLE, "foot_to": FEET_SIT,
    "w": w_down,
    "pelvis_h": lambda t: smooth(0.10, 0.70, t),
    "pelvis_v": lambda t: smooth(0.20, 0.76, t),
    # contacto con el asiento: compresion y pequeno rebote
    "pelvis_extra": lambda t: -1.6 * bump(t, 0.80, 0.045) + 0.4 * bump(t, 0.88, 0.04),
    "lean": lambda t: keyed([(0.0, 0.0), (0.08, 0.0), (0.50, 28.0), (0.80, 4.0), (0.90, -3.0), (1.0, 0.0)], t),
    # mirada abajo buscando el asiento al principio
    "head_extra": lambda t: 9.0 * bump(t, 0.18, 0.10),
    "reach": lambda t: 14.0 * bump(t, 0.52, 0.16),
    "foot_step": {"r": (0.0, 0.20, 4.0), "l": (0.08, 0.28, 3.0)},
})
act_down = write_action("MM_Sit_Down", sit_down)


# ---- MM_Stand_Up (1.7 s) ----
def w_up(group, t):
    if group == "arms":
        return smooth(0.35, 0.85, t)  # las manos empujan sobre los muslos y luego se sueltan
    if group == "trunk":
        return smooth(0.30, 0.92, t)
    if group == "legs":
        return smooth(0.15, 0.80, t)
    return smooth(0.20, 0.85, t)


stand_up = build_transition({
    "frames": 51,
    "from_basis": SIT_BASIS, "to_basis": IDLE_START_BASIS,
    "pelvis_from": POSE_SIT["pelvis"].translation, "pelvis_to": IDLE_START["pelvis"].translation,
    "foot_from": FEET_SIT, "foot_to": FEET_IDLE,
    "w": w_up,
    "pelvis_h": lambda t: smooth(0.15, 0.62, t),
    "pelvis_v": lambda t: smooth(0.26, 0.80, t),
    "pelvis_extra": lambda t: 0.0,
    "lean": lambda t: keyed([(0.0, 0.0), (0.30, 32.0), (0.48, 26.0), (0.80, 2.0), (0.90, -2.0), (1.0, 0.0)], t),
    "head_extra": lambda t: -4.0 * bump(t, 0.35, 0.15),
    "reach": lambda t: 8.0 * bump(t, 0.45, 0.12),
    "foot_step": {"l": (0.74, 0.90, 3.0), "r": (0.82, 0.99, 4.0)},
})
act_up = write_action("MM_Stand_Up", stand_up)


# ---- MM_Sit_Idle_Relaxed (4 s en bucle: respiracion + leve balanceo) ----
def build_idle_loop(frames=120):
    out = []
    for f in range(frames + 1):
        t = f / frames
        apply_basis(SIT_BASIS)
        breath = math.sin(2 * math.pi * t * 2.0)  # 2 respiraciones en 4 s
        sway = math.sin(2 * math.pi * t + 0.8)
        rotate_world("spine_03", X, -0.6 * breath)
        rotate_world("spine_05", X, -0.4 * breath)
        for s in ("l", "r"):
            pb = arm.pose.bones["clavicle_" + s]
            m = pb.matrix.copy()
            m.translation = m.translation + Vector((0, 0, 0.0025 * (breath + 1) * 0.5))
            pb.matrix = m
            update()
        rotate_world("head", Z, 2.0 * sway)
        rotate_world("head", X, 0.8 * math.sin(2 * math.pi * t))
        rotate_world("pelvis", Vector((0, 1, 0)), 0.6 * math.sin(2 * math.pi * t + 2.0))
        plant_feet(FEET_SIT)
        out.append(read_visual())
    return out


act_idle = write_action("MM_Sit_Idle_Relaxed", build_idle_loop())

# Comprobaciones: pies plantados y continuidad
def foot_drift(frames_vis, s):
    p = [fv["foot_" + s].translation for fv in frames_vis]
    return max((q - p[0]).length for q in p) * 100


print("CHECK sit_down start-vs-idle pelvis cm", round((sit_down[0]["pelvis"].translation - IDLE_START["pelvis"].translation).length * 100, 2))
print("CHECK sit_down end-vs-sit pelvis cm", round((sit_down[-1]["pelvis"].translation - POSE_SIT["pelvis"].translation).length * 100, 2))
print("CHECK stand_up end-vs-idle pelvis cm", round((stand_up[-1]["pelvis"].translation - IDLE_START["pelvis"].translation).length * 100, 2))
for name, fr in (("sit_down", sit_down), ("stand_up", stand_up)):
    for s in ("l", "r"):
        end = fr[-1]["foot_" + s].translation
        print("CHECK", name, "foot", s, "end_err_cm",
              round((end - (FEET_SIT if name == "sit_down" else FEET_IDLE)[s].translation).length * 100, 2))
knee_err = max((sit_down[-1]["calf_" + s].translation - POSE_SIT["calf_" + s].translation).length for s in ("l", "r"))
print("CHECK sit_down end knee err cm", round(knee_err * 100, 2))

# Dejar la accion de sentarse activa para revisar el .blend
arm.animation_data.action = act_down
scene.frame_start = 0
scene.frame_end = 54

# Banco de referencia (no se exporta): asiento a 45 cm, 50 cm de fondo, respaldo detras
pelvis_sit = POSE_SIT["pelvis"].translation
bpy.ops.mesh.primitive_cube_add(size=1.0)
bench = bpy.context.active_object
bench.name = "REF_Bench_Seat"
bench.location = (pelvis_sit.x, pelvis_sit.y, 0.45)
bench.scale = (1.8, 0.5, 0.06)
bpy.ops.mesh.primitive_cube_add(size=1.0)
back = bpy.context.active_object
back.name = "REF_Bench_Back"
back.location = (pelvis_sit.x, pelvis_sit.y + 0.22, 0.73)
back.scale = (1.8, 0.06, 0.34)

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT_DIR, "Manny_Sit.blend"))

# ----------------------------------------------------------------------------------------------
# Exportar FBX para Unreal (Manny + acciones, sin banco)
# ----------------------------------------------------------------------------------------------
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True)
mesh.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.export_scene.fbx(
    filepath=os.path.join(OUT_DIR, "Manny_Sit.fbx"),
    use_selection=True,
    object_types={"ARMATURE", "MESH"},
    apply_unit_scale=True,
    apply_scale_options="FBX_SCALE_NONE",
    add_leaf_bones=False,
    bake_anim=True,
    bake_anim_use_all_bones=True,
    bake_anim_use_nla_strips=False,
    bake_anim_use_all_actions=True,
    bake_anim_force_startend_keying=True,
    bake_anim_simplify_factor=0.0,
    mesh_smooth_type="FACE",
)
print("EXPORT_DONE")
