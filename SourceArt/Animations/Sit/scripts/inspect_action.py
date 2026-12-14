"""Comprueba si la accion importada tiene claves distintas entre frames."""
import sys
import bpy

fbx = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx, use_anim=True)

arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
ad = arm.animation_data
print("ANIMDATA", ad is not None, ad.action.name if ad and ad.action else None,
      getattr(ad, "action_slot", None) and ad.action_slot.identifier)

act = ad.action if ad else None
curves = []
if act is not None:
    if hasattr(act, "layers") and act.layers:
        for layer in act.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    curves.extend(bag.fcurves)
    if not curves and hasattr(act, "fcurves"):
        curves = list(act.fcurves)
print("FCURVES", len(curves))
moving = 0
for fc in curves:
    vals = [k.co[1] for k in fc.keyframe_points]
    if vals and max(vals) - min(vals) > 1e-3:
        moving += 1
        if moving <= 12:
            print("  MOVES", fc.data_path, fc.array_index, len(vals), round(min(vals), 3), round(max(vals), 3))
print("MOVING_CURVES", moving)
