"""The Stalker: a person made by build_person.py (see there for OPTIONS and
how the animations are moved over) in a long hooded robe, with what
MakeHuman has no asset for added here:

  * the robe and its hood (two items sharing one texture name) dyed together,
    by OPTIONS "robe": {"texture": stem, "colour": [r, g, b]};
  * a mask: a pale, blank oval shell in front of the face, with two dark
    eye holes (painted in its picture) and nothing else, made to the head's
    own measure and carried by the head bone. OPTIONS "mask": {"colour": [r, g, b], "socket": [r, g, b],
    "stand": metres it stands off the tip of the nose, "eye": [half width,
    half height] of each hole}.

Runs as build_person.py does (export_character.py passes SOURCES, OPTIONS
and CLIPS on).
"""

import math
import runpy
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector

OPTIONS = globals().get("OPTIONS", {})


def log(message):
    print(f"[export] {message}", flush=True)


def dye_all(stem, colour):
    """Every image from a file called `stem` recoloured: its pattern and shading kept (as build_person's dye)."""
    colour = np.array(colour, dtype=np.float32)
    count = 0
    for image in bpy.data.images:
        if stem not in (Path(image.name).stem, Path(image.filepath).stem, Path(Path(image.name).stem).stem):
            continue
        pixels = np.empty(len(image.pixels), dtype=np.float32)
        image.pixels.foreach_get(pixels)
        pixels = pixels.reshape(-1, 4)
        brightness = pixels[:, :3] @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
        visible = pixels[:, 3] > 0.5
        average = float(brightness[visible].mean()) if visible.any() else float(brightness.mean())
        pixels[:, :3] = np.clip((brightness / max(average, 1e-3))[:, None] * colour[None, :], 0.0, 1.0)
        image.pixels.foreach_set(pixels.ravel())
        image.pack()
        count += 1
    if count == 0:
        raise RuntimeError(f"robe: no texture called {stem}")
    log(f"dyed {stem} ({count} images): {tuple(float(c) for c in colour)}")


def mask_material(colour, socket, eyes):
    """The mask's picture: old painted wood or bone, paler than anything
    round it, blotched and a little dirty towards its edge, with its two eye
    holes painted dark. `eyes(u, v)` says how far into a hole each point of
    the picture is (0 outside, 1 well in)."""
    size = 512
    random = np.random.default_rng(7)
    ys, xs = np.mgrid[0:size, 0:size].astype(np.float32) / size

    def blotches(cells):
        coarse = random.random((cells + 1, cells + 1)).astype(np.float32)
        gx, gy = xs * cells, ys * cells
        x0, y0 = np.floor(gx).astype(int), np.floor(gy).astype(int)
        fx, fy = gx - x0, gy - y0
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        top = coarse[y0, x0] * (1 - fx) + coarse[y0, x0 + 1] * fx
        bottom = coarse[y0 + 1, x0] * (1 - fx) + coarse[y0 + 1, x0 + 1] * fx
        return top * (1 - fy) + bottom * fy

    shade = 0.86 + 0.14 * blotches(5) + 0.07 * (blotches(19) - 0.5) + 0.03 * (random.random((size, size)).astype(np.float32) - 0.5)
    stains = np.clip((blotches(6) - 0.6) * 2.5, 0.0, 1.0)  # A few darker, yellower patches
    u = xs * 2.0 - 1.0
    v = ys * 2.0 - 1.0
    edge = np.clip((np.sqrt(u * u + v * v) - 0.72) / 0.28, 0.0, 1.0)  # Grime gathered towards the edge of the oval
    hole = eyes(u, v)
    rim = np.clip(eyes(u, v, 1.5) * 1.6, 0.0, 1.0) * 0.35  # Shadowed round each hole
    pixels = np.empty((size, size, 4), dtype=np.float32)
    for channel, (base, stained) in enumerate(zip(colour, (0.55, 0.47, 0.3))):
        value = base * shade * (1.0 - 0.3 * edge)
        value = (value * (1.0 - 0.3 * stains) + stained * 0.3 * stains) * (1.0 - rim)
        pixels[:, :, channel] = value * (1.0 - hole) + socket[channel] * hole
    pixels[:, :, 3] = 1.0
    image = bpy.data.images.new("stalker_mask", size, size, alpha=False)
    image.pixels.foreach_set(np.clip(pixels, 0.0, 1.0).ravel())
    image.pack()
    material = bpy.data.materials.new("stalker_mask")
    material.use_nodes = True
    nodes = material.node_tree.nodes
    shader = nodes["Principled BSDF"]
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    material.node_tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    shader.inputs["Roughness"].default_value = 0.6
    shader.inputs["Metallic"].default_value = 0.0
    return material


def head_measure(rig):
    """The face, from the body's own points carried by the head: the tip of the
    nose (the person faces -Y), how wide the head is, and the eyes."""
    body = max((o for o in bpy.data.objects if o.type == "MESH" and "head" in o.vertex_groups and len(o.data.vertices) > 3000),
               key=lambda o: len(o.data.vertices))
    group = body.vertex_groups["head"].index
    points = []
    for vertex in body.data.vertices:
        weight = next((g.weight for g in vertex.groups if g.group == group), 0.0)
        if weight > 0.6:
            points.append(body.matrix_world @ vertex.co)
    if len(points) < 100:
        raise RuntimeError("mask: the body has no head to measure")
    nose = min(points, key=lambda p: p.y)
    width = max(abs(p.x) for p in points)
    eyes = next((o for o in bpy.data.objects if o.type == "MESH" and "low-poly" in o.name.lower()), None)
    if eyes is None:
        raise RuntimeError("mask: no eyes to place the holes by")
    eye_points = [eyes.matrix_world @ v.co for v in eyes.data.vertices]
    right = [p for p in eye_points if p.x > 0.0]
    eye = sum(right, Vector()) / len(right)
    front = min(p.y for p in right)
    return nose, width, Vector((abs(eye.x), front, eye.z))


def add_mask(rig):
    options = OPTIONS.get("mask", {})
    colour = options.get("colour", [0.78, 0.76, 0.7])
    socket = options.get("socket", [0.004, 0.004, 0.004])
    stand = options.get("stand", 0.006)
    eye_half = options.get("eye", [0.02, 0.012])
    nose, head_width, eye = head_measure(rig)

    # An oval from above the brow to under the chin, wider at the cheekbones, curving back round the face.
    top = eye.z + 0.075
    bottom = nose.z - 0.085
    middle = (top + bottom) * 0.5
    half_height = (top - bottom) * 0.5
    half_width = min(head_width * 0.92, 0.082)
    front = nose.y - stand
    columns, rows = 24, 30

    def outline(v):  # Half the width at height v (-1 chin .. 1 brow)
        return half_width * math.sqrt(max(1.0 - abs(v) ** 2.6, 0.0)) * (0.84 + 0.16 * (v + 1.0) * 0.5)

    def point(u, v):
        x = u * outline(v)
        z = middle + v * half_height
        back = 9.5 * x * x + 2.2 * (z - (nose.z + 0.01)) ** 2  # Curved round the face, and a little top to bottom
        return Vector((x, front + back, z))

    mesh = bmesh.new()
    uv = mesh.loops.layers.uv.new("UVMap")
    grid = [[mesh.verts.new(point(-1.0 + 2.0 * c / columns, -1.0 + 2.0 * r / rows)) for c in range(columns + 1)] for r in range(rows + 1)]
    for r in range(rows):
        for c in range(columns):
            corners = [grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]]
            if len({tuple(round(k, 6) for k in v.co) for v in corners}) < 4:
                continue  # The points at chin and brow, where the oval closes
            face = mesh.faces.new(corners)
            for loop, (cc, rr) in zip(face.loops, ((c, r), (c + 1, r), (c + 1, r + 1), (c, r + 1))):
                loop[uv].uv = (cc / columns, rr / rows)
    bmesh.ops.remove_doubles(mesh, verts=mesh.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces)
    for face in mesh.faces:  # Out of the face: towards -Y
        if face.normal.y > 0.0:
            face.normal_flip()
    data = bpy.data.meshes.new("mask")
    mesh.to_mesh(data)
    mesh.free()

    def eyes(u, v, grown=1.0):
        """How far into an eye hole each point (u across, v up, both -1..1) of the mask is: the holes are level,
        a little wider apart than the eyes, soft at the edge over about a millimetre."""
        widths = half_width * np.sqrt(np.clip(1.0 - np.abs(v) ** 2.6, 0.0, 1.0)) * (0.84 + 0.16 * (v + 1.0) * 0.5)
        x = u * widths
        z = middle + v * half_height
        inside = np.zeros_like(x)
        for side in (-1.0, 1.0):
            reach = np.sqrt(((x - side * eye.x) / (eye_half[0] * grown)) ** 2 + ((z - eye.z) / (eye_half[1] * grown)) ** 2)
            inside = np.maximum(inside, np.clip((1.0 - reach) / (0.08 if grown == 1.0 else 0.6), 0.0, 1.0))
        return inside

    data.materials.append(mask_material(colour, socket, eyes))
    for polygon in data.polygons:
        polygon.use_smooth = True
    mask = bpy.data.objects.new("mask", data)
    bpy.context.scene.collection.objects.link(mask)
    mask.matrix_world = rig.matrix_world.copy()
    data.transform(rig.matrix_world.inverted())
    group = mask.vertex_groups.new(name="head")
    group.add(list(range(len(data.vertices))), 1.0, "REPLACE")
    mask.parent = rig
    modifier = mask.modifiers.new("Armature", "ARMATURE")
    modifier.object = rig
    log(f"mask: {len(data.polygons)} faces, {2.0 * half_width:.3f} m wide, {top - bottom:.3f} m tall, {stand * 1000:.0f} mm off the nose")


def build():
    person = Path(__file__).with_name("build_person.py")
    runpy.run_path(str(person), init_globals={"SOURCES": globals().get("SOURCES", "assets_src"), "OPTIONS": OPTIONS,
                                              "CLIPS": globals().get("CLIPS", [])}, run_name="__build__")
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for bone in rig.pose.bones:  # At rest, whatever the last animation left
        bone.location = (0.0, 0.0, 0.0)
        bone.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
    bpy.context.view_layer.update()
    robe = OPTIONS.get("robe")
    if robe:
        dye_all(robe["texture"], robe["colour"])
    add_mask(rig)


if __name__ == "__build__":
    build()
