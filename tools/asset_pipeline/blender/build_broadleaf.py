"""Builds the broadleaf trees and leafy bushes for export_model.py to export
(the "broadleaf" entry in assets.json): birches, alders and hazel-like
bushes, each in three shapes, and each as a full model and a lighter one
for far away ("<name>_low").

Poly Haven's broadleaf trees model every leaf, millions of triangles a
tree, and thinned to a game's budget they stand bare. So these are made
the way games make them: a trunk and limbs of real geometry, and the
foliage as cards, flat squares each carrying a picture of a leafy spray.
The pictures are taken here from Poly Haven's `tree_small_02` (CC0): four
views of slabs of its crown, rendered flat-lit against nothing, make one
1024 x 1024 atlas. The cards' normals point outwards from the middle of
the crown, so the crown is lit as one rounded mass, not as a heap of
flat squares.

    birch_a/b/c    11-15 m, a slender white trunk, a narrow hanging crown
    alder_a/b/c    9-12 m, a dark trunk, a broad rounded crown
    leafy_bush_a/b/c  1.6-3 m, several stems from the ground

Blender coordinates (metres, Z up); every model stands on the origin.
Runs inside Blender with TEXTURES set to the folder holding the AmbientCG
downloads (assets_src/ambientcg); the Poly Haven tree is looked for beside
it (assets_src/polyhaven/tree_small_02, fetched by the "tree_small_02"
entry). The same seed always gives the same trees.
"""

import math
import random
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
LEAF_SOURCE = TEXTURES.parent / "polyhaven" / "tree_small_02" / "tree_small_02_1k.gltf"
WORK = Path(__file__).resolve().parent.parent / "build"

ATLAS_CELL = 512          # Pixels per leaf picture; the atlas is 2 x 2 of them
CARD_VIEW = 1.5           # Metres of crown each picture shows
BARK_TILE = 1.2           # Metres of trunk per repeat of the bark texture
BARK_PIXELS = 512         # The bark textures are reduced to this (every model file carries its own copies)


# ------------------------------------------------------------ leaf pictures

def clear_scene():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)


def bake_leaf_atlas():
    """Renders four slabs of the source tree's crown, each from a different
    side, into one RGBA image: leaves and twigs, lit evenly, nothing behind."""
    clear_scene()
    bpy.ops.import_scene.gltf(filepath=str(LEAF_SOURCE))
    tree = [obj for obj in bpy.data.objects if obj.type == "MESH"]
    # Only leaves and twigs: the trunk and thick limbs are modelled.
    for obj in tree:
        trunk = [i for i, slot in enumerate(obj.material_slots) if slot.material and slot.material.name.endswith("_trunk")]
        if trunk:
            bm = bmesh.new()
            bm.from_mesh(obj.data)
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index in trunk], context="FACES")
            bm.to_mesh(obj.data)
            bm.free()

    scene = bpy.context.scene
    world = bpy.data.worlds.new("leaf_bake")
    world.use_nodes = True
    background = world.node_tree.nodes["Background"]
    background.inputs[0].default_value = (1.0, 1.0, 1.0, 1.0)
    background.inputs[1].default_value = 1.15
    scene.world = world
    for engine in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            scene.render.engine = engine
            break
        except TypeError:
            continue
    scene.render.film_transparent = True
    scene.render.resolution_x = ATLAS_CELL
    scene.render.resolution_y = ATLAS_CELL
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"

    camera_data = bpy.data.cameras.new("leaf_bake")
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = CARD_VIEW
    camera = bpy.data.objects.new("leaf_bake", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera

    # Where to look: (azimuth in degrees, the middle of the slab, its thickness).
    views = [
        (0.0, Vector((0.25, -0.1, 3.55)), 1.1),
        (95.0, Vector((-0.2, 0.3, 3.2)), 1.0),
        (190.0, Vector((0.0, -0.4, 3.7)), 1.2),
        (285.0, Vector((0.3, 0.2, 3.0)), 1.0),
    ]
    WORK.mkdir(exist_ok=True)
    atlas = np.zeros((ATLAS_CELL * 2, ATLAS_CELL * 2, 4), dtype=np.float32)
    for index, (azimuth, middle, thickness) in enumerate(views):
        direction = Vector((math.cos(math.radians(azimuth)), math.sin(math.radians(azimuth)), 0.0))
        camera.location = middle - direction * 10.0
        camera.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        camera_data.clip_start = 10.0 - thickness / 2.0
        camera_data.clip_end = 10.0 + thickness / 2.0
        path = WORK / f"broadleaf_leaf_{index}.png"
        scene.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
        image = bpy.data.images.load(str(path))
        pixels = np.empty(ATLAS_CELL * ATLAS_CELL * 4, dtype=np.float32)
        image.pixels.foreach_get(pixels)
        bpy.data.images.remove(image)
        cell = pixels.reshape(ATLAS_CELL, ATLAS_CELL, 4)
        row, column = divmod(index, 2)
        atlas[row * ATLAS_CELL:(row + 1) * ATLAS_CELL, column * ATLAS_CELL:(column + 1) * ATLAS_CELL] = cell

    # Sprays fade out towards the edge of their square, so cards never show a straight cut.
    span = np.linspace(-1.0, 1.0, ATLAS_CELL)
    distance = np.sqrt(span[None, :] ** 2 + span[:, None] ** 2)
    fade = np.clip((1.02 - distance) / 0.12, 0.0, 1.0)
    atlas[..., 3] *= np.tile(fade, (2, 2))
    # A little more solid (the game cuts out below half), and leaf colour under the see-through
    # parts, so smaller mip levels do not darken the edges.
    alpha = np.clip(atlas[..., 3] * 1.6, 0.0, 1.0)
    solid = alpha > 0.5
    mean = atlas[..., :3][solid].mean(axis=0) if solid.any() else np.array([0.2, 0.3, 0.1], dtype=np.float32)
    atlas[..., :3] = np.where(solid[..., None], atlas[..., :3], mean)
    atlas[..., 3] = alpha

    result = bpy.data.images.new("broadleaf_leaves", ATLAS_CELL * 2, ATLAS_CELL * 2, alpha=True)
    result.pixels.foreach_set(atlas.reshape(-1))
    result.file_format = "PNG"
    result.alpha_mode = "STRAIGHT"
    result.filepath_raw = str(WORK / "broadleaf_leaves.png")
    result.save()

    clear_scene()
    for mesh in list(bpy.data.meshes):
        if mesh.users == 0:
            bpy.data.meshes.remove(mesh)
    scene.render.film_transparent = False
    coverage = float(solid.mean())
    print(f"[export] leaf atlas: {coverage * 100:.0f}% covered")
    return result


def birch_bark_image():
    """White birch bark: chalky, with dark horizontal lenticels and a few black scars."""
    rng = np.random.default_rng(11)
    width, height = 512, 512
    base = np.empty((height, width, 3), dtype=np.float32)
    base[:] = (0.80, 0.79, 0.74)
    # Soft blotches of grey and cream.
    noise = rng.random((height // 16, width // 16)).astype(np.float32)
    noise = np.kron(noise, np.ones((16, 16), dtype=np.float32))
    for _ in range(3):
        noise = (noise + np.roll(noise, 5, 0) + np.roll(noise, -5, 0) + np.roll(noise, 5, 1) + np.roll(noise, -5, 1)) / 5.0
    base *= (0.86 + 0.24 * noise)[..., None]
    # Lenticels: short dark dashes across the trunk.
    for _ in range(520):
        y = int(rng.integers(0, height))
        x = int(rng.integers(0, width))
        length = int(rng.integers(8, 70))
        thick = int(rng.integers(1, 3))
        dark = float(rng.uniform(0.25, 0.7))
        columns = (np.arange(x, x + length)) % width
        for row in range(y, y + thick):
            base[row % height, columns] *= dark
    # Scars: black lens-shaped patches where branches were.
    yy, xx = np.mgrid[0:height, 0:width]
    for _ in range(9):
        cy, cx = rng.integers(0, height), rng.integers(0, width)
        rx, ry = rng.uniform(14, 34), rng.uniform(5, 12)
        dx = np.minimum(np.abs(xx - cx), width - np.abs(xx - cx)) / rx
        dy = np.minimum(np.abs(yy - cy), height - np.abs(yy - cy)) / ry
        patch = np.clip(1.2 - (dx * dx + dy * dy), 0.0, 1.0)
        base *= (1.0 - 0.85 * patch)[..., None]
    rgba = np.concatenate([np.clip(base, 0.0, 1.0), np.ones((height, width, 1), dtype=np.float32)], axis=2)
    image = bpy.data.images.new("birch_bark", width, height, alpha=False)
    image.pixels.foreach_set(rgba.reshape(-1))
    image.file_format = "JPEG"
    image.filepath_raw = str(WORK / "birch_bark.jpg")
    image.save()
    return image


# ---------------------------------------------------------------- materials

def image_material(name, image, alpha=False, roughness=0.8, tint=None):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Roughness"].default_value = roughness
    node = nodes.new("ShaderNodeTexImage")
    node.image = image
    links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    if alpha:
        links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
    if tint:
        mat["game_tint"] = list(tint) + [1.0]
    return mat


def ambientcg_material(name, texture_id, tint=None):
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
        if max(node.image.size) > BARK_PIXELS:  # (After the colour space: changing that reads the file again)
            node.image.scale(BARK_PIXELS, BARK_PIXELS)  # A trunk a hand or two across does not need more
        return node

    links.new(image("Color", False).outputs["Color"], bsdf.inputs["Base Color"])
    links.new(image("Roughness", True).outputs["Color"], bsdf.inputs["Roughness"])
    normal_map = nodes.new("ShaderNodeNormalMap")
    links.new(image("NormalGL", True).outputs["Color"], normal_map.inputs["Color"])
    links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    if tint:
        mat["game_tint"] = list(tint) + [1.0]
    return mat


# ------------------------------------------------------------------- shapes

class Shape:
    """A tree as lists: limbs (each a line of points with a radius at each) and leaf cards."""

    def __init__(self):
        self.limbs = []   # (points, radii, sides)
        self.cards = []   # (centre, size, yaw, tilt, cell, flip)
        self.crown = Vector((0.0, 0.0, 1.0))


def limb_points(rng, start, direction, length, steps, droop, wander):
    """A limb growing from `start`: it wanders a little and sags towards its end."""
    points = [start.copy()]
    heading = direction.normalized()
    position = start.copy()
    for step in range(1, steps + 1):
        t = step / steps
        heading = heading + Vector((rng.uniform(-wander, wander), rng.uniform(-wander, wander), rng.uniform(-wander, wander) - droop * t))
        heading.normalize()
        position = position + heading * (length / steps)
        points.append(position.copy())
    return points


def along(points, t):
    """The point a fraction t of the way along a line of points, and the heading there."""
    scaled = t * (len(points) - 1)
    index = min(int(scaled), len(points) - 2)
    a, b = points[index], points[index + 1]
    return a.lerp(b, scaled - index), (b - a).normalized()


def make_tree(seed, species):
    rng = random.Random(seed)
    shape = Shape()
    height = rng.uniform(*species["height"])
    base_radius = rng.uniform(*species["trunk_radius"])
    lean = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0.0)) * species["lean"]

    # The trunk: nearly straight, flaring at the foot, tapering to a whip.
    steps = 12
    trunk = [Vector((0.0, 0.0, -0.25))]
    for step in range(1, steps + 1):
        t = step / steps
        bend = lean * (t * t) * height + Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0.0)) * 0.08 * t
        trunk.append(Vector((bend.x, bend.y, t * height)))
    radii = [base_radius * 1.45]
    for step in range(1, steps + 1):
        t = step / steps
        radii.append(base_radius * ((1.0 - t) ** species["taper"]) * (1.0 + 0.3 * math.exp(-t * 14.0)) + 0.012)
    shape.limbs.append((trunk, radii, 8))

    crown_low = species["crown_start"] * height
    shape.crown = Vector((lean.x * height * 0.5, lean.y * height * 0.5, (crown_low + height) * 0.5))

    def trunk_at(z):
        return along(trunk, min(max((z + 0.25) / (height + 0.25), 0.0), 1.0))[0]

    def trunk_radius_at(z):
        t = min(max(z / height, 0.0), 1.0)
        return base_radius * ((1.0 - t) ** species["taper"]) + 0.012

    # Limbs, spiralling up the trunk; longest in the lower middle of the crown.
    count = rng.randint(*species["limbs"])
    azimuth = rng.uniform(0.0, math.tau)
    for index in range(count):
        t = (index + rng.uniform(0.1, 0.9)) / count
        z = crown_low + (height * 0.97 - crown_low) * t
        azimuth += 2.399963 + rng.uniform(-0.5, 0.5)
        profile = math.sin(math.pi * (0.12 + 0.88 * t) ** species["crown_shape"])
        length = species["crown_radius"] * (0.35 + 0.65 * profile) * rng.uniform(0.8, 1.15)
        rise = math.radians(rng.uniform(*species["limb_rise"])) * (1.0 - 0.5 * (1.0 - t))  # Lower limbs lie flatter
        direction = Vector((math.cos(azimuth) * math.cos(rise), math.sin(azimuth) * math.cos(rise), math.sin(rise)))
        start = trunk_at(z)
        points = limb_points(rng, start, direction, length, 5, species["droop"], 0.12)
        limb_radius = min(trunk_radius_at(z) * 0.55, 0.02 + length * 0.018)
        limb_radii = [limb_radius * (1.0 - 0.85 * (i / 5)) + 0.006 for i in range(6)]
        shape.limbs.append((points, limb_radii, 5))

        # Twigs off the limb, each ending in leaves.
        for _ in range(rng.randint(*species["twigs"])):
            where = rng.uniform(0.35, 0.95)
            origin, heading = along(points, where)
            side = heading.cross(Vector((0.0, 0.0, 1.0)))
            side = side.normalized() if side.length > 0.01 else Vector((1.0, 0.0, 0.0))
            out = (heading * rng.uniform(0.2, 0.8) + side * rng.choice((-1.0, 1.0)) * rng.uniform(0.5, 1.0) +
                   Vector((0.0, 0.0, rng.uniform(-0.2, 0.5))))
            twig_length = length * rng.uniform(0.2, 0.4)
            twig = limb_points(rng, origin, out, twig_length, 3, species["droop"] * 1.5, 0.15)
            shape.limbs.append((twig, [0.016, 0.012, 0.008, 0.005], 3))
            add_cards(rng, shape, twig[-1], species)
            if rng.random() < 0.6:
                add_cards(rng, shape, twig[1], species, scale=0.85)
        # ...and along and at the end of the limb itself.
        add_cards(rng, shape, points[-1], species)
        add_cards(rng, shape, along(points, 0.6)[0], species, scale=0.9)

    # The top.
    for _ in range(3):
        add_cards(rng, shape, trunk[-1] + Vector((rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(-0.6, 0.1))), species)
    return shape


def make_bush(seed, species):
    rng = random.Random(seed)
    shape = Shape()
    height = rng.uniform(*species["height"])
    shape.crown = Vector((0.0, 0.0, height * 0.45))
    stems = rng.randint(*species["limbs"])
    azimuth = rng.uniform(0.0, math.tau)
    for index in range(stems):
        azimuth += math.tau / stems + rng.uniform(-0.4, 0.4)
        rise = math.radians(rng.uniform(*species["limb_rise"]))
        direction = Vector((math.cos(azimuth) * math.cos(rise), math.sin(azimuth) * math.cos(rise), math.sin(rise)))
        start = Vector((math.cos(azimuth) * 0.08, math.sin(azimuth) * 0.08, -0.1))
        length = height * rng.uniform(0.75, 1.1)
        points = limb_points(rng, start, direction, length, 5, species["droop"], 0.14)
        shape.limbs.append((points, [0.035 * (1.0 - 0.8 * (i / 5)) + 0.006 for i in range(6)], 4))
        for where in (0.4, 0.62, 0.82, 1.0):
            position = along(points, where)[0] + Vector((rng.uniform(-0.15, 0.15), rng.uniform(-0.15, 0.15), rng.uniform(-0.1, 0.1)))
            add_cards(rng, shape, position, species, scale=0.75 + 0.35 * where)
    # The middle, so there is no hole between the stems.
    for _ in range(3):
        add_cards(rng, shape, Vector((rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), height * rng.uniform(0.3, 0.6))), species)
    return shape


def add_cards(rng, shape, position, species, scale=1.0):
    """A spray of leaves at `position`: one card, hung below the twig where the species' leaves hang."""
    size = rng.uniform(*species["card"]) * scale
    centre = position + Vector((0.0, 0.0, -size * species["hang"]))
    shape.cards.append((centre, size, rng.uniform(0.0, math.pi), rng.uniform(-species["card_tilt"], species["card_tilt"]),
                        rng.randrange(4), rng.random() < 0.5))


# ------------------------------------------------------------------- meshes

def build_object(name, shape, bark, leaves, detail):
    """The mesh of a shape: at detail 1 everything; lower, fewer sides and fewer, bigger cards."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()
    card_vertices = []

    for limb_index, (points, radii, sides) in enumerate(shape.limbs):
        if detail < 1.0:
            if sides <= 3:
                continue  # No twigs from far away
            sides = 5 if limb_index == 0 else 3
        tube(bm, uv, points, radii, sides)

    step = 1 if detail >= 1.0 else 2
    grow = 1.0 if detail >= 1.0 else 1.4
    for index, (centre, size, yaw, tilt, cell, flip) in enumerate(shape.cards):
        if index % step:
            continue
        half = size * grow / 2.0
        column, row = cell % 2, cell // 2
        u0, u1 = (column * 0.5, column * 0.5 + 0.5) if not flip else (column * 0.5 + 0.5, column * 0.5)
        v0, v1 = row * 0.5, row * 0.5 + 0.5
        # Two upright squares crossing at right angles, leaning a little.
        for turn in (0.0, math.pi / 2.0):
            rotation = Matrix.Rotation(yaw + turn, 3, "Z") @ Matrix.Rotation(tilt, 3, "X")
            corners = [Vector((-half, 0.0, -half)), Vector((half, 0.0, -half)), Vector((half, 0.0, half)), Vector((-half, 0.0, half))]
            vertices = [bm.verts.new(centre + rotation @ corner) for corner in corners]
            face = bm.faces.new(vertices)
            face.material_index = 1
            face.smooth = True
            for loop, coordinate in zip(face.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                loop[uv].uv = coordinate
            card_vertices.extend(vertices)

    bm.verts.index_update()
    bm.normal_update()
    card_indices = {vertex.index for vertex in card_vertices}
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(bark)
    mesh.materials.append(leaves)

    # Leaves are lit as one rounded crown: their normals point out from its middle (and a little up).
    normals = []
    for vertex in mesh.vertices:
        if vertex.index in card_indices:
            outward = vertex.co - shape.crown
            outward.z = outward.z * 0.8 + 0.6
            normals.append(outward.normalized() if outward.length > 1e-4 else Vector((0.0, 0.0, 1.0)))
        else:
            normals.append(vertex.normal.copy())
    if hasattr(mesh, "use_auto_smooth"):
        mesh.use_auto_smooth = True
    mesh.normals_split_custom_set_from_vertices(normals)

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def tube(bm, uv, points, radii, sides):
    """A limb: rings of `sides` vertices round each point, joined by quads, closed at the tip."""
    rings = []
    reference = Vector((0.0, 0.0, 1.0))
    travelled = 0.0
    lengths = []
    for index, point in enumerate(points):
        if index > 0:
            travelled += (point - points[index - 1]).length
        lengths.append(travelled)
    wraps = max(1, round(math.tau * max(radii) / BARK_TILE))
    previous_normal = None
    for index, point in enumerate(points):
        tangent = (points[min(index + 1, len(points) - 1)] - points[max(index - 1, 0)]).normalized()
        if previous_normal is None:
            helper = reference if abs(tangent.dot(reference)) < 0.9 else Vector((1.0, 0.0, 0.0))
            normal = tangent.cross(helper).normalized()
        else:
            normal = (previous_normal - tangent * previous_normal.dot(tangent)).normalized()
        previous_normal = normal
        binormal = tangent.cross(normal)
        ring = []
        for side in range(sides + 1):  # The last repeats the first, for the texture's seam
            angle = math.tau * side / sides
            ring.append(bm.verts.new(point + (normal * math.cos(angle) + binormal * math.sin(angle)) * radii[index]))
        rings.append(ring)
    for index in range(len(rings) - 1):
        for side in range(sides):
            face = bm.faces.new((rings[index][side], rings[index][side + 1], rings[index + 1][side + 1], rings[index + 1][side]))
            face.material_index = 0
            face.smooth = True
            coordinates = ((side, index), (side + 1, index), (side + 1, index + 1), (side, index + 1))
            for loop, (s, i) in zip(face.loops, coordinates):
                loop[uv].uv = (wraps * s / sides, lengths[i] / BARK_TILE)


# ------------------------------------------------------------------ species

BIRCH = {
    "height": (11.0, 15.0), "trunk_radius": (0.13, 0.18), "taper": 0.75, "lean": 0.03,
    "crown_start": 0.38, "crown_radius": 2.6, "crown_shape": 0.8, "limbs": (15, 19), "limb_rise": (35.0, 60.0),
    "droop": 0.22, "twigs": (2, 3), "card": (1.25, 1.7), "card_tilt": 0.25, "hang": 0.3,
}
ALDER = {
    "height": (9.0, 12.5), "trunk_radius": (0.17, 0.24), "taper": 0.85, "lean": 0.02,
    "crown_start": 0.3, "crown_radius": 3.4, "crown_shape": 1.0, "limbs": (15, 20), "limb_rise": (15.0, 45.0),
    "droop": 0.1, "twigs": (2, 4), "card": (1.4, 1.9), "card_tilt": 0.5, "hang": 0.05,
}
BUSH = {
    "height": (1.6, 3.0), "limbs": (6, 9), "limb_rise": (40.0, 75.0), "droop": 0.12,
    "card": (0.9, 1.3), "card_tilt": 0.6, "hang": 0.0,
}


def build():
    atlas = bake_leaf_atlas()
    birch_bark = image_material("birch_bark", birch_bark_image(), roughness=0.75)
    alder_bark = ambientcg_material("alder_bark", "Bark012", tint=(0.62, 0.6, 0.58))
    bush_bark = ambientcg_material("bush_bark", "Bark012", tint=(0.8, 0.75, 0.7))
    # One picture of leaves, three greens: birch light and yellowish, alder dark, the bushes between.
    birch_leaves = image_material("birch_leaves", atlas, alpha=True, tint=(1.0, 1.0, 0.72))
    alder_leaves = image_material("alder_leaves", atlas, alpha=True, tint=(0.62, 0.78, 0.6))
    bush_leaves = image_material("bush_leaves", atlas, alpha=True, tint=(0.82, 0.92, 0.66))

    for index, letter in enumerate("abc"):
        for name, maker, species, bark, leaves, seed in (
                ("birch", make_tree, BIRCH, birch_bark, birch_leaves, 100),
                ("alder", make_tree, ALDER, alder_bark, alder_leaves, 200),
                ("leafy_bush", make_bush, BUSH, bush_bark, bush_leaves, 300)):
            shape = maker(seed + index, species)
            full = build_object(f"{name}_{letter}", shape, bark, leaves, 1.0)
            low = build_object(f"{name}_{letter}_low", shape, bark, leaves, 0.5)
            print(f"[export] {full.name}: {len(shape.limbs)} limbs, {len(shape.cards)} sprays of leaves, "
                  f"{len(full.data.polygons) * 2} / {len(low.data.polygons) * 2} triangles")


if __name__ in ("__build__", "__main__"):
    build()
