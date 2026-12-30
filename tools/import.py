"""Gravelocke runs this inside Blender, to turn a 3D file into a model it can use.

Arguments after "--": the file, where to write the .obj, and the folder for its pictures.
"""
import os
import sys

import bpy

source, target, pictures = map(os.path.abspath, sys.argv[sys.argv.index("--") + 1:])
kind = os.path.splitext(source)[1].lower()
if kind == ".blend":
    bpy.ops.wm.open_mainfile(filepath=source, use_scripts=False)
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if kind == ".fbx":
        bpy.ops.import_scene.fbx(filepath=source)
    else:
        bpy.ops.import_scene.gltf(filepath=source)

# Save each picture that a material uses as a PNG in the project.
for material in bpy.data.materials:
    if not material.node_tree:
        continue
    for node in material.node_tree.nodes:
        image = node.image if node.type == "TEX_IMAGE" else None
        if not image or not image.has_data and not image.pixels:
            continue
        name = os.path.splitext(bpy.path.basename(image.filepath) or image.name)[0]
        path = os.path.join(pictures, bpy.path.clean_name(name) + ".png")
        if image.filepath_raw != path:
            image.filepath_raw = path
            image.file_format = "PNG"
            image.save()

if not any(o.type == "MESH" for o in bpy.data.objects):
    sys.exit("There are no meshes in this file.")
os.makedirs(os.path.dirname(target), exist_ok=True)
bpy.ops.wm.obj_export(
    filepath=target,
    export_triangulated_mesh=True,
    export_colors=True,
    export_materials=True,
    path_mode="ABSOLUTE",
    forward_axis="NEGATIVE_Z",
    up_axis="Y",
)
