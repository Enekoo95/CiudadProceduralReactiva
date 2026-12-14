"""Altura de la pelvis por accion y frame (para detectar frames erroneos)."""
import bpy

scene = bpy.context.scene
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
for name in ("MM_Sit_Down", "MM_Stand_Up", "MM_Sit_Idle_Relaxed"):
    act = bpy.data.actions[name]
    arm.animation_data.action = act
    slot = arm.animation_data.action_slot
    vals = []
    for f in (0, 1, 2, int(act.frame_range[1] // 2), int(act.frame_range[1])):
        scene.frame_set(f)
        bpy.context.view_layer.update()
        vals.append((f, round(arm.pose.bones["pelvis"].head.z * 100, 1)))
    print("PELVIS_Z", name, tuple(act.frame_range), slot.identifier if slot else None, vals)
