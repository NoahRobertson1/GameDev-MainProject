"""Builds the abandoned farmhouse in an empty Blender scene, for
export_model.py to export (see the "farmhouse" entry in assets.json).

Made from code rather than kept as a .blend so it can be rebuilt, read and
changed like any other source file. Everything is laid out in game
coordinates (metres, y up, +Z towards the front door) and matches the
collision boxes in data/locations/farmhouse.json:

    footprint 8 x 6 m, raised floor at 0.54 m, walls 4 m high and 0.2 m thick,
    doorway 1.2 x 2.2 m in the middle of the front wall, porch 4 x 2 m with
    two steps, gable roof pitched at 35 degrees with the ridge front to back.

Objects named "door_*" make the separate door model: its origin is the
middle of the hinge edge (x = 0, half-way up), like the door entity in the
game, and the panel extends along +X. Everything else is the house.

Runs inside Blender with TEXTURES set to the folder holding the AmbientCG
downloads (assets_src/ambientcg).
"""

import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))

FLOOR = 0.54     # Top of the raised floor
WALL_TOP = 4.54  # Top of the walls
HALF_X = 4.0     # Half the width
HALF_Z = 3.0     # Half the depth
WALL = 0.2       # Wall thickness
PITCH = math.radians(35.0)
RIDGE = WALL_TOP + HALF_X * math.tan(PITCH)
DOOR_LEFT, DOOR_RIGHT, DOOR_TOP = -0.6, 0.6, FLOOR + 2.2


# ------------------------------------------------------------------ helpers

def to_blender(x, y, z):
    """Game (x, up, z towards the front) to Blender (x, -z, up)."""
    return Vector((x, -z, y))


def material(name, texture_id, tile, tint=None):
    """A PBR material using an AmbientCG 1K-JPG set. `tile` is metres per
    texture repeat; `tint` (RGB 0-1) multiplies the colour in the game."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Metallic"].default_value = 0.0

    def image(suffix, non_colour):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(str(TEXTURES / texture_id / f"{texture_id}_1K-JPG_{suffix}.jpg"), check_existing=True)
        if non_colour:
            node.image.colorspace_settings.name = "Non-Color"
        return node

    links.new(image("Color", False).outputs["Color"], bsdf.inputs["Base Color"])
    links.new(image("Roughness", True).outputs["Color"], bsdf.inputs["Roughness"])
    normal_map = nodes.new("ShaderNodeNormalMap")
    links.new(image("NormalGL", True).outputs["Color"], normal_map.inputs["Color"])
    links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    mat["tile"] = tile
    if tint:
        mat["game_tint"] = list(tint) + [1.0]  # Applied to the exported glTF as its colour factor
    return mat


def project_uvs(obj, tile, along_slope=False):
    """Texture coordinates in metres / tile, projected onto each face's own
    plane: u runs horizontally, v up the face (or up the slope of a roof);
    along_slope swaps them."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    uv_layer = bm.loops.layers.uv.verify()
    up = Vector((0.0, 0.0, 1.0))
    for face in bm.faces:
        normal = face.normal
        if abs(normal.z) > 0.99:
            u_axis, v_axis = Vector((1.0, 0.0, 0.0)), Vector((0.0, 1.0, 0.0))
        else:
            u_axis = up.cross(normal).normalized()
            v_axis = normal.cross(u_axis).normalized()
        if along_slope:
            u_axis, v_axis = v_axis, u_axis
        for loop in face.loops:
            position = obj.matrix_world @ loop.vert.co
            loop[uv_layer].uv = (position.dot(u_axis) / tile, position.dot(v_axis) / tile)
    bm.to_mesh(obj.data)
    bm.free()


def solid(name, corners, mat, along_slope=False):
    """A six-sided solid from 8 corners in game coordinates: the bottom four
    then the top four, each counter-clockwise seen from above."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    verts = [bm.verts.new(to_blender(*corner)) for corner in corners]
    for indices in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        bm.faces.new([verts[i] for i in indices])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    project_uvs(obj, mat["tile"], along_slope)
    return obj


def box(name, x0, x1, y0, y1, z0, z1, mat):
    return solid(name, [(x0, y0, z1), (x1, y0, z1), (x1, y0, z0), (x0, y0, z0),
                        (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], mat)


def prism(name, points, z0, z1, mat):
    """A flat shape (x, y points, counter-clockwise seen from +Z) extruded from z0 to z1."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    back = [bm.verts.new(to_blender(x, y, z0)) for x, y in points]
    front = [bm.verts.new(to_blender(x, y, z1)) for x, y in points]
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    count = len(points)
    for i in range(count):
        j = (i + 1) % count
        bm.faces.new([back[i], back[j], front[j], front[i]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    project_uvs(obj, mat["tile"])
    return obj


def board(name, centre, length, width, thickness, angle, facing, mat):
    """A plank lying flat against a wall. `facing` is the wall's outward
    direction ("x+", "x-", "z+", "z-"); `angle` turns it in the wall's plane."""
    cx, cy, cz = centre
    c, s = math.cos(angle), math.sin(angle)
    along = (length * 0.5 * c, length * 0.5 * s)
    across = (-width * 0.5 * s, width * 0.5 * c)
    flat = [(-along[0] - across[0], -along[1] - across[1]), (along[0] - across[0], along[1] - across[1]),
            (along[0] + across[0], along[1] + across[1]), (-along[0] + across[0], -along[1] + across[1])]
    corners = []
    for depth in (0.0, thickness):
        for a, b in flat:
            if facing == "z+":
                corners.append((cx + a, cy + b, cz + depth))
            elif facing == "z-":
                corners.append((cx - a, cy + b, cz - depth))
            elif facing == "x+":
                corners.append((cx + depth, cy + b, cz - a))
            else:
                corners.append((cx - depth, cy + b, cz + a))
    obj = solid(name, corners, mat)
    return obj


# ------------------------------------------------------------- the house

def clear_scene():
    if bpy.app.background:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        return
    # In an open Blender (e.g. previewing through the MCP add-on), resetting
    # to factory settings would unload add-ons; remove everything instead.
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.images):
        for block in list(collection):
            if block.users == 0:
                collection.remove(block)


def build():
    clear_scene()

    siding = material("farmhouse_siding", "WoodSiding008", 2.0)
    roof = material("farmhouse_roof", "CorrugatedSteel006A", 2.0, tint=(0.62, 0.6, 0.52))  # Faded, dirty paint
    planks = material("farmhouse_planks", "Planks037A", 2.0)
    stone = material("farmhouse_stone", "Bricks106A", 1.5)
    trim = material("farmhouse_trim", "Planks037A", 2.0, tint=(0.72, 0.70, 0.64))
    dark = material("farmhouse_dark", "Planks037A", 2.0, tint=(0.08, 0.07, 0.06))

    # Stone foundation under the raised floor, and the floorboards on top of it.
    box("foundation", -HALF_X, HALF_X, 0.0, FLOOR, -HALF_Z, HALF_Z, stone)
    box("floor", -HALF_X + WALL, HALF_X - WALL, FLOOR, FLOOR + 0.004, -HALF_Z + WALL, HALF_Z - WALL, planks)

    # Walls; the front one has the doorway.
    box("wall_back", -HALF_X, HALF_X, FLOOR, WALL_TOP, -HALF_Z, -HALF_Z + WALL, siding)
    box("wall_left", -HALF_X, -HALF_X + WALL, FLOOR, WALL_TOP, -HALF_Z + WALL, HALF_Z - WALL, siding)
    box("wall_right", HALF_X - WALL, HALF_X, FLOOR, WALL_TOP, -HALF_Z + WALL, HALF_Z - WALL, siding)
    box("wall_front_left", -HALF_X, DOOR_LEFT, FLOOR, WALL_TOP, HALF_Z - WALL, HALF_Z, siding)
    box("wall_front_right", DOOR_RIGHT, HALF_X, FLOOR, WALL_TOP, HALF_Z - WALL, HALF_Z, siding)
    box("wall_front_lintel", DOOR_LEFT, DOOR_RIGHT, DOOR_TOP, WALL_TOP, HALF_Z - WALL, HALF_Z, siding)

    # Gables closing the ends of the roof.
    gable = [(-HALF_X, WALL_TOP), (HALF_X, WALL_TOP), (0.0, RIDGE)]
    prism("gable_front", gable, HALF_Z - WALL, HALF_Z, siding)
    prism("gable_back", gable, -HALF_Z, -HALF_Z + WALL, siding)

    # Corrugated roof: two sloping sheets overhanging the walls, and a ridge cap.
    overhang, depth_overhang, thickness = 0.5, 0.45, 0.1
    eave_drop = overhang * math.tan(PITCH)
    for side in (-1.0, 1.0):
        x_ridge, x_eave = 0.0, side * (HALF_X + overhang)
        y_ridge, y_eave = RIDGE + 0.02, WALL_TOP - eave_drop
        z0, z1 = -HALF_Z - depth_overhang, HALF_Z + depth_overhang
        bottom = [(x_eave, y_eave, z1), (x_ridge, y_ridge, z1), (x_ridge, y_ridge, z0), (x_eave, y_eave, z0)]
        if side > 0:
            bottom = [bottom[1], bottom[0], bottom[3], bottom[2]]
        top = [(x, y + thickness, z) for x, y, z in bottom]
        solid(f"roof_{'left' if side < 0 else 'right'}", bottom + top, roof, along_slope=False)
    box("roof_ridge", -0.18, 0.18, RIDGE + 0.06, RIDGE + 0.16, -HALF_Z - depth_overhang, HALF_Z + depth_overhang, roof)

    # Painted corner boards.
    for x in (-HALF_X - 0.03, HALF_X - 0.12):
        for z in (-HALF_Z - 0.03, HALF_Z - 0.12):
            box(f"corner_{x:+.0f}_{z:+.0f}", x, x + 0.15, FLOOR, WALL_TOP, z, z + 0.15, trim)

    # Boarded-up windows: a dark opening, a frame, and planks nailed across.
    windows = [("x-", -HALF_X, -1.4), ("x-", -HALF_X, 1.4), ("x+", HALF_X, -1.4), ("x+", HALF_X, 1.4),
               ("z-", 0.0, -HALF_Z), ("z+", -2.3, HALF_Z), ("z+", 2.3, HALF_Z)]
    for index, (facing, a, b) in enumerate(windows):
        sill, width, height = FLOOR + 1.0, 1.0, 1.25
        centre_y = sill + height * 0.5
        if facing in ("x-", "x+"):
            centre = (a, centre_y, b)
        else:
            centre = (a, centre_y, b)
        name = f"window_{index}"
        board(name + "_hole", centre, width, height, 0.02, 0.0, facing, dark)
        board(name + "_frame_top", (centre[0], sill + height + 0.05, centre[2]) if facing[0] == "z" else (centre[0], sill + height + 0.05, centre[2]),
              width + 0.24, 0.1, 0.05, 0.0, facing, trim)
        board(name + "_frame_bottom", (centre[0], sill - 0.05, centre[2]), width + 0.3, 0.1, 0.07, 0.0, facing, trim)
        for side in (-1.0, 1.0):
            offset = side * (width * 0.5 + 0.05)
            position = (centre[0] + offset, centre_y, centre[2]) if facing[0] == "z" else (centre[0], centre_y, centre[2] - offset * (1 if facing == "x+" else -1))
            board(f"{name}_frame_{'l' if side < 0 else 'r'}", position, height + 0.2, 0.1, 0.05, math.pi / 2, facing, trim)
        tilts = (0.08, -0.12, 0.05) if index % 2 == 0 else (-0.06, 0.1, 0.55)
        for plank, (height_fraction, tilt) in enumerate(zip((0.2, 0.55, 0.85), tilts)):
            board(f"{name}_plank_{plank}", (centre[0], sill + height * height_fraction, centre[2]),
                  width + 0.25, 0.16, 0.09, tilt, facing, planks)

    # A small attic window in the front gable, boarded the same way.
    attic = (0.0, WALL_TOP + 0.9, HALF_Z)
    board("attic_hole", attic, 0.6, 0.6, 0.02, 0.0, "z+", dark)
    board("attic_plank_0", (0.0, WALL_TOP + 0.8, HALF_Z), 0.8, 0.14, 0.08, 0.6, "z+", planks)
    board("attic_plank_1", (0.0, WALL_TOP + 1.0, HALF_Z), 0.8, 0.14, 0.09, -0.5, "z+", planks)

    # Door frame.
    box("doorframe_left", DOOR_LEFT - 0.12, DOOR_LEFT, FLOOR, DOOR_TOP + 0.12, HALF_Z, HALF_Z + 0.05, trim)
    box("doorframe_right", DOOR_RIGHT, DOOR_RIGHT + 0.12, FLOOR, DOOR_TOP + 0.12, HALF_Z, HALF_Z + 0.05, trim)
    box("doorframe_top", DOOR_LEFT - 0.12, DOOR_RIGHT + 0.12, DOOR_TOP, DOOR_TOP + 0.12, HALF_Z, HALF_Z + 0.05, trim)

    # Stone chimney rising through the right-hand roof.
    box("chimney", 2.2, 2.85, WALL_TOP - 0.5, RIDGE - 0.6, -1.3, -0.65, stone)
    box("chimney_cap", 2.14, 2.91, RIDGE - 0.6, RIDGE - 0.5, -1.36, -0.59, stone)

    # Porch: a plank deck on the same raised level, two steps, posts and a lean-to roof.
    box("porch_deck", -2.0, 2.0, 0.0, FLOOR, HALF_Z, HALF_Z + 2.0, planks)
    box("step_upper", -0.8, 0.8, 0.0, 0.36, HALF_Z + 2.0, HALF_Z + 2.3, planks)
    box("step_lower", -0.8, 0.8, 0.0, 0.18, HALF_Z + 2.3, HALF_Z + 2.6, planks)
    porch_roof_back, porch_roof_front = WALL_TOP - 1.25, WALL_TOP - 1.65
    for x in (-1.85, 1.85):
        box(f"porch_post_{x:+.0f}", x - 0.07, x + 0.07, FLOOR, porch_roof_front, HALF_Z + 1.78, HALF_Z + 1.92, trim)
    box("porch_beam", -2.0, 2.0, porch_roof_front - 0.14, porch_roof_front, HALF_Z + 1.76, HALF_Z + 1.94, trim)
    porch_bottom = [(-2.2, porch_roof_back, HALF_Z), (2.2, porch_roof_back, HALF_Z),
                    (2.2, porch_roof_front, HALF_Z + 2.25), (-2.2, porch_roof_front, HALF_Z + 2.25)]
    porch_bottom = [porch_bottom[3], porch_bottom[2], porch_bottom[1], porch_bottom[0]]
    solid("porch_roof", porch_bottom + [(x, y + 0.08, z) for x, y, z in porch_bottom], roof, along_slope=False)

    # The door: planks with a Z brace, 1.2 x 2.2 m and 8 cm thick, with its
    # origin half-way up the hinge edge.
    box("door_panel", 0.0, 1.2, -1.1, 1.1, -0.04, 0.04, planks)
    for y in (-0.85, 0.85):
        box(f"door_rail_{'low' if y < 0 else 'high'}", 0.06, 1.14, y - 0.07, y + 0.07, 0.04, 0.07, trim)
    solid("door_brace", [(0.12, -0.85, 0.07), (0.3, -0.85, 0.07), (0.3, -0.85, 0.04), (0.12, -0.85, 0.04),
                         (0.9, 0.85, 0.07), (1.08, 0.85, 0.07), (1.08, 0.85, 0.04), (0.9, 0.85, 0.04)], trim)
    box("door_handle", 1.0, 1.06, -0.1, 0.02, 0.07, 0.13, dark)


# export_model.py runs this script as __build__; build_hut.py loads it for its helpers.
if __name__ == "__build__":
    build()
