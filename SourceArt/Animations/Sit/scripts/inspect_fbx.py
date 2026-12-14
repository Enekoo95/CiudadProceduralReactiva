"""Inspecciona el FBX exportado de Unreal (Manny con MM_Idle en 0-29 y MM_Sit_Idle en 30-39)."""
import sys
import bpy

fbx = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx, use_anim=True)

scene = bpy.context.scene
for ob in bpy.data.objects:
    print("OBJ", ob.name, ob.type, tuple(round(v, 3) for v in ob.scale), ob.parent.name if ob.parent else "-")
for act in bpy.data.actions:
    print("ACTION", act.name, tuple(act.frame_range))

arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
print("BONES", len(arm.data.bones))
print("ROOT CHILDREN", [b.name for b in arm.data.bones if b.parent is None])

def world(bone, frame):
    scene.frame_set(frame)
    pb = arm.pose.bones[bone]
    return arm.matrix_world @ pb.head

for f in (0, 15, 35):
    print("FRAME", f)
    for b in ("root", "pelvis", "spine_03", "head", "foot_l", "foot_r", "ball_l", "calf_l", "hand_l", "hand_r"):
        if b in arm.pose.bones:
            p = world(b, f)
            print("  ", b, tuple(round(v, 4) for v in p))

# Ejes locales de algunos huesos en reposo (espacio armature)
for b in ("pelvis", "spine_01", "thigh_l", "calf_l", "foot_l"):
    bone = arm.data.bones[b]
    m = bone.matrix_local
    print("REST", b, "x", tuple(round(v, 2) for v in m.col[0][:3]), "y", tuple(round(v, 2) for v in m.col[1][:3]), "z", tuple(round(v, 2) for v in m.col[2][:3]))
