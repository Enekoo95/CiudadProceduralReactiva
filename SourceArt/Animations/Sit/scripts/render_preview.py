"""
Renderiza una hoja de contactos de una accion del Manny_Sit.blend (vista lateral + 3/4).
Uso: blender --background <Manny_Sit.blend> --python render_preview.py -- <accion> <png_salida> <frames,separados,por,comas>
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
action_name, out_png, frames = argv[0], argv[1], [int(x) for x in argv[2].split(",")]

scene = bpy.context.scene
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
arm.animation_data.action = bpy.data.actions[action_name]

scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "OBJECT"
scene.render.resolution_x = 360
scene.render.resolution_y = 420
scene.render.film_transparent = False
scene.world = scene.world or bpy.data.worlds.new("W")

for o in bpy.data.objects:
    if o.name.startswith("REF_"):
        o.color = (0.55, 0.35, 0.2, 1)
    elif o.type == "MESH":
        o.color = (0.8, 0.8, 0.82, 1)

# Suelo
bpy.ops.mesh.primitive_plane_add(size=6)
bpy.context.active_object.color = (0.3, 0.3, 0.32, 1)

cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = 2.3
cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam

views = {
    "side": (Vector((4.0, -0.2, 0.9)), Vector((0.0, -0.2, 0.85))),
    "34": (Vector((2.8, -3.0, 1.5)), Vector((0.0, -0.2, 0.75))),
}

tiles = []
tmp = os.path.join(os.path.dirname(out_png), "_tile.png")
for vname, (pos, look) in views.items():
    row = []
    for f in frames:
        scene.frame_set(f)
        cam.location = pos
        d = look - pos
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = tmp
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(tmp)
        w, h = img.size
        px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
        bpy.data.images.remove(img)
        row.append(px)
    tiles.append(np.concatenate(row, axis=1))
sheet = np.concatenate(tiles[::-1], axis=0)  # pixels de Blender van de abajo a arriba
H, W = sheet.shape[:2]
out = bpy.data.images.new("sheet", width=W, height=H, alpha=True)
out.pixels = sheet.ravel()
out.filepath_raw = out_png
out.file_format = "PNG"
out.save()
os.remove(tmp)
print("SHEET", out_png, W, H)
