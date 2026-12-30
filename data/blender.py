# Runs inside Blender, and turns a file into something Gravelocke can read quickly. The editor starts it with:
#   Blender -b --factory-startup -Y --python data/blender.py -- chair.blend .imported/chair.blend.model
#
# Every corner of every triangle becomes one line: its place, the way it faces, its spot on the texture, and its
# colour. Everything in the file ends up as one model, where it was in Blender.
import math
import os
import sys

import bpy
from mathutils import Euler, Vector

MOST = 20000  # The most triangles. PS1 models had a few hundred.
source, out = sys.argv[sys.argv.index("--") + 1:]
notes = []


class Problem(Exception):
    pass


def above(socket):
    """All the nodes that lead to a socket."""
    found, todo = [], [link.from_node for link in socket.links]
    while todo:
        node = todo.pop(0)
        if node not in found:
            found.append(node)
            todo += [link.from_node for s in node.inputs for link in s.links]
    return found


def to_srgb(n):
    n = min(max(n, 0.0), 1.0)
    return n * 12.92 if n <= 0.0031308 else 1.055 * n ** (1 / 2.4) - 0.055


def save_picture(image, has_holes, path):
    """Saves a copy of a texture as a small PNG."""
    try:
        wide, high = image.size
        dots = [0.0] * (wide * high * 4)
        image.pixels.foreach_get(dots)
    except Exception:
        wide = 0
    if not wide or not image.has_data:
        notes.append(f"It can't find the picture {os.path.basename(image.filepath) or image.name}. In Blender, choose File, External Data, Pack Resources, and save.")
        return False
    if not has_holes:
        dots[3::4] = [1.0] * (wide * high)
    copy = bpy.data.images.new("copy", wide, high, alpha=True)
    copy.alpha_mode = "STRAIGHT"
    copy.pixels.foreach_set(dots)
    by = min(256 / max(wide, high), 1)
    if by < 1:
        copy.scale(max(int(wide * by), 1), max(int(high * by), 1))
    copy.filepath_raw = path
    copy.file_format = "PNG"
    copy.save()
    return True


class Paint:
    """What a material looks like: one picture, one colour, or colours painted on the corners."""

    def __init__(self, material, number):
        self.picture = ""
        self.color = (0.9, 0.9, 0.9)
        self.is_painted = False
        self.move = None
        self.lines = []
        if not material:
            return
        self.color = tuple(to_srgb(c) for c in material.diffuse_color[:3])
        shaders = [n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED"] if material.node_tree else []
        if not shaders:
            return
        base = shaders[0].inputs["Base Color"]
        self.color = tuple(to_srgb(c) for c in base.default_value[:3])
        for node in above(base):
            if node.type in ("VERTEX_COLOR", "ATTRIBUTE"):
                self.is_painted = True
                self.color = (1, 1, 1)
            if node.type == "TEX_IMAGE" and node.image and not self.picture:
                name = f"{os.path.basename(out)[:-6]}_{number}.png"
                if save_picture(node.image, shaders[0].inputs["Alpha"].is_linked, os.path.join(os.path.dirname(out), name)):
                    self.picture = name
                    self.color = (1, 1, 1)
                    for before in above(node.inputs["Vector"]):
                        if before.type == "MAPPING":
                            self.move = before

    def spot(self, u, v):
        if self.move:
            at = Vector((u, v, 0)) * Vector(self.move.inputs["Scale"].default_value)
            at.rotate(Euler(self.move.inputs["Rotation"].default_value))
            u, v = (at + Vector(self.move.inputs["Location"].default_value))[:2]
        # Blender counts up from the bottom of a picture, and we count down from the top.
        return u, 1 - v


def is_open(mesh):
    """Whether you can see the inside: some edge has only one side to it."""
    # Some files give every side its own corners, so go by where the corners are.
    at = [tuple(round(n, 4) for n in v.co) for v in mesh.vertices]
    sides = {}
    for p in mesh.polygons:
        for a, b in p.edge_keys:
            key = (min(at[a], at[b]), max(at[a], at[b]))
            sides[key] = sides.get(key, 0) + 1
    return any(n == 1 for n in sides.values())


def volume(mesh):
    """Below 0 if the whole thing is inside out."""
    at = [v.co for v in mesh.vertices]
    return sum(at[a].dot(at[b].cross(at[c])) for a, b, c in (t.vertices for t in mesh.loop_triangles))


def read():
    if source.endswith(".blend"):
        bpy.ops.wm.open_mainfile(filepath=source, load_ui=False, use_scripts=False)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        if source.endswith(".glb"):
            bpy.ops.import_scene.gltf(filepath=source)
        elif source.endswith(".obj"):
            bpy.ops.wm.obj_import(filepath=source)
        elif source.endswith(".fbx"):
            bpy.ops.wm.fbx_import(filepath=source)


def convert():
    paints, count = {}, 0
    scene = bpy.context.evaluated_depsgraph_get()
    for one in scene.object_instances:
        thing = one.object
        if thing.type not in ("MESH", "CURVE", "SURFACE", "FONT", "META") or thing.original.hide_render or not one.show_self:
            continue
        mesh = thing.to_mesh()
        if not mesh or not mesh.polygons:
            continue
        place = one.matrix_world.copy()
        mesh.calc_loop_triangles()
        count += len(mesh.loop_triangles)
        if count > MOST:
            raise Problem(f"It has more than {MOST} triangles. PS1 models had a few hundred. Blender's Decimate modifier can bring that down.")
        turned = place.to_3x3().inverted_safe().transposed()
        has_back = is_open(mesh)
        # Mirroring something turns it inside out.
        is_flipped = (place.determinant() < 0) != (not has_back and volume(mesh) < 0)
        layer = next((l for l in mesh.uv_layers if l.active_render), None)
        painted = mesh.color_attributes.active_color
        for t in mesh.loop_triangles:
            slot = min(t.material_index, max(len(thing.material_slots) - 1, 0))
            material = thing.material_slots[slot].material if thing.material_slots else None
            key = material.name if material else ""
            if key not in paints:
                paints[key] = Paint(material, len(paints))
            paint = paints[key]
            lines = []
            for i in range(3):
                loop, vertex = t.loops[i], t.vertices[i]
                at = place @ mesh.vertices[vertex].co
                front = (turned @ Vector(t.split_normals[i])).normalized()
                if volume_is_wrong(is_flipped, place):
                    front.negate()
                u, v = paint.spot(*layer.uv[loop].vector) if layer else (0, 0)
                r, g, b = paint.color
                if paint.is_painted and painted:
                    r, g, b = painted.data[loop if painted.domain == "CORNER" else vertex].color_srgb[:3]
                lines.append((at, front, u, v, r, g, b))
            if is_flipped:
                lines.reverse()
            paint.lines += lines
            if has_back:
                paint.lines += [(at, -front, *rest) for at, front, *rest in reversed(lines)]
        thing.to_mesh_clear()
    if not count:
        raise Problem("There's nothing to see in it.")
    return paints.values(), count


def volume_is_wrong(is_flipped, place):
    """Whether the sides themselves face the wrong way, not counting mirroring."""
    return is_flipped != (place.determinant() < 0)


def main():
    os.makedirs(os.path.dirname(out), exist_ok=True)
    problem = out + ".problem"
    if os.path.exists(problem):
        os.remove(problem)
    try:
        time = os.stat(source).st_mtime_ns
        read()
        paints, count = convert()
        with open(out + ".part", "w") as f:
            f.write(f"gravelocke model 1\ntriangles {count}\n")
            for note in notes:
                f.write(f"note {note}\n")
            for paint in paints:
                if not paint.lines:
                    continue
                f.write(f"part {paint.picture}\n")
                for at, front, *rest in paint.lines:
                    # Blender's up is Z, and ours is Y.
                    numbers = [at.x, at.z, -at.y, front.x, front.z, -front.y, *rest]
                    f.write(" ".join(f"{n:.5f}".rstrip("0").rstrip(".") if math.isfinite(n) else "0" for n in numbers) + "\n")
        # With the same time as its source, we can tell when that has changed.
        os.utime(out + ".part", ns=(time, time))
        os.replace(out + ".part", out)
    except Exception as e:
        with open(problem, "w") as f:
            f.write(str(e) if isinstance(e, Problem) else "Blender couldn't read it.")
        print(repr(e))
        sys.stdout.flush()
        os._exit(1)


main()
