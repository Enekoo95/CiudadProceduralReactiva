"""Datos del rig: transformaciones de objetos, huesos y posiciones en espacio armature."""
import sys
import bpy

fbx = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx, use_anim=True)
scene = bpy.context.scene
print("UNITS", scene.unit_settings.system, scene.unit_settings.scale_length, "FPS", scene.render.fps, scene.render.fps_base)

for ob in bpy.data.objects:
    print("OBJ", ob.name, ob.type, "loc", tuple(round(v, 3) for v in ob.location),
          "rot", tuple(round(v, 3) for v in ob.rotation_euler), "scale", tuple(round(v, 4) for v in ob.scale),
          "parent", ob.parent.name if ob.parent else "-", "ptype", ob.parent_type)

arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
print("BONENAMES", " ".join(b.name for b in arm.data.bones))

for f in (1, 36):
    scene.frame_set(f)
    print("ARMSPACE FRAME", f)
    for b in ("pelvis", "spine_01", "spine_05", "neck_01", "head", "thigh_l", "calf_l", "foot_l", "ball_l",
              "thigh_r", "calf_r", "foot_r", "upperarm_l", "lowerarm_l", "hand_l", "hand_r", "ik_foot_l"):
        pb = arm.pose.bones[b]
        print("   ", b, "head", tuple(round(v, 2) for v in pb.head), "tail", tuple(round(v, 2) for v in pb.tail))
