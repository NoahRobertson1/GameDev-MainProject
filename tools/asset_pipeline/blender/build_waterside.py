"""Builds the small plants no download covers, for export_model.py to export
(the "waterside" entry in assets.json): what grows at the water's edge, on
the water, and out of the damp forest floor.

    reeds_a/b/c          clumps of common reed, 1.8-2.6 m, with plumes
    cattails_a/b         clumps of bulrush: strap leaves and brown heads, 1.3-1.9 m
    rush_tuft_a/b/c      low dark tufts of rushes, 0.4-0.8 m
    lily_pads_a/b        a patch of lily pads lying on the water (the origin at the water's surface)
    mushrooms_bolete, mushrooms_fly_agaric, mushrooms_chanterelle   a few mushrooms each

Everything is flat strips and simple solids sharing one small texture,
painted here: leaf blades (green, and dry), a reed plume, a lily pad, and
flat colours for the mushrooms. Blades are whole strips cut to shape by
the texture's transparency.

Blender coordinates (metres, Z up); every model stands on the origin.
The same seed always gives the same plants.
"""

import math
import random
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

WORK = Path(__file__).resolve().parent.parent / "build"
SIZE = 512

# Where each picture sits in the texture: (u0, v0, u1, v1).
GREEN_BLADE = (0.0, 0.0, 0.125, 1.0)
DARK_BLADE = (0.125, 0.0, 0.25, 1.0)
DRY_BLADE = (0.25, 0.0, 0.375, 1.0)
STEM = (0.375, 0.0, 0.5, 1.0)
PLUME = (0.5, 0.5, 0.75, 1.0)
LILY_PAD = (0.5, 0.0, 0.75, 0.5)
RED_CAP = (0.75, 0.75, 1.0, 1.0)
BROWN = (0.75, 0.5, 1.0, 0.75)
PALE = (0.75, 0.25, 1.0, 0.5)
YELLOW = (0.75, 0.0, 1.0, 0.25)


def clear_scene():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)


# ------------------------------------------------------------------ texture

def paint_texture():
    rng = np.random.default_rng(5)
    image = np.zeros((SIZE, SIZE, 4), dtype=np.float32)  # Row 0 is the bottom (v = 0)

    def region(box):
        u0, v0, u1, v1 = box
        return slice(int(v0 * SIZE), int(v1 * SIZE)), slice(int(u0 * SIZE), int(u1 * SIZE))

    def blade(box, base, tip, rib):
        rows, columns = region(box)
        height, width = rows.stop - rows.start, columns.stop - columns.start
        v = np.linspace(0.0, 1.0, height)[:, None]
        x = np.linspace(-1.0, 1.0, width)[None, :]
        colour = np.array(base)[None, None, :] * (1.0 - v[..., None]) + np.array(tip)[None, None, :] * v[..., None]
        colour = colour * (0.85 + 0.3 * rng.random((1, width, 1)))            # Streaks along its length
        colour = colour + np.array(rib)[None, None, :] * np.exp(-(x[..., None] * 9.0) ** 2) * 0.35  # The midrib
        half_width = 0.92 * (1.0 - v ** 2.2) + 0.04                           # Tapering to a point
        alpha = np.clip((half_width - np.abs(x)) * 8.0, 0.0, 1.0)
        image[rows, columns, :3] = np.clip(colour, 0.0, 1.0)
        image[rows, columns, 3] = alpha

    blade(GREEN_BLADE, (0.16, 0.26, 0.08), (0.36, 0.46, 0.16), (0.3, 0.35, 0.15))
    blade(DARK_BLADE, (0.08, 0.15, 0.06), (0.17, 0.27, 0.1), (0.1, 0.15, 0.06))
    blade(DRY_BLADE, (0.42, 0.36, 0.2), (0.62, 0.55, 0.34), (0.3, 0.25, 0.1))

    # A stem: a straight stalk, green below and straw above, with joints.
    rows, columns = region(STEM)
    height, width = rows.stop - rows.start, columns.stop - columns.start
    v = np.linspace(0.0, 1.0, height)[:, None]
    x = np.linspace(-1.0, 1.0, width)[None, :]
    colour = np.array((0.25, 0.33, 0.12))[None, None, :] * (1.0 - v[..., None]) + np.array((0.6, 0.53, 0.3))[None, None, :] * v[..., None]
    joints = 1.0 - 0.35 * (np.abs(((v * 7.0) % 1.0) - 0.5) < 0.04)
    image[rows, columns, :3] = colour * joints[..., None] * (1.0 - 0.3 * np.abs(x[..., None]))
    image[rows, columns, 3] = np.clip((0.55 - np.abs(x)) * 6.0, 0.0, 1.0) * np.ones_like(v)

    # A reed's plume: a ragged, drooping feather of purplish brown.
    rows, columns = region(PLUME)
    height, width = rows.stop - rows.start, columns.stop - columns.start
    v = np.linspace(0.0, 1.0, height)[:, None]
    x = np.linspace(-1.0, 1.0, width)[None, :]
    outline = np.sin(np.clip(v, 0.0, 1.0) * math.pi) ** 0.7 * 0.75
    ragged = rng.random((height // 2, width // 2)).astype(np.float32)
    ragged = np.kron(ragged, np.ones((2, 2), dtype=np.float32))
    strands = 0.5 + 0.5 * np.sin((x * 14.0 + v * 9.0) * math.pi)
    alpha = np.clip((outline - np.abs(x)) * 5.0, 0.0, 1.0) * (0.45 + 0.75 * ragged * strands)
    colour = np.array((0.36, 0.26, 0.24))[None, None, :] * (0.75 + 0.5 * ragged[..., None])
    image[rows, columns, :3] = np.clip(colour, 0.0, 1.0)
    image[rows, columns, 3] = np.clip(alpha * 1.5, 0.0, 1.0)

    # A lily pad: a round leaf with a notch, veins running out from the stalk.
    rows, columns = region(LILY_PAD)
    height, width = rows.stop - rows.start, columns.stop - columns.start
    y = np.linspace(-1.0, 1.0, height)[:, None]
    x = np.linspace(-1.0, 1.0, width)[None, :]
    radius = np.sqrt(x * x + y * y)
    angle = np.arctan2(y, x)
    notch = (np.abs(angle) < 0.16 + 0.1 * radius) & (x > 0.0)
    veins = 0.5 + 0.5 * np.cos(angle * 16.0)
    colour = np.array((0.14, 0.27, 0.1))[None, None, :] * (0.85 + 0.25 * veins[..., None] * radius[..., None])
    colour = colour * (1.0 - 0.25 * (radius[..., None] > 0.86))  # A darker rim
    blotch = rng.random((height // 8, width // 8)).astype(np.float32)
    blotch = np.kron(blotch, np.ones((8, 8), dtype=np.float32))
    colour = colour * (0.9 + 0.2 * blotch[..., None])
    image[rows, columns, :3] = np.clip(colour, 0.0, 1.0)
    image[rows, columns, 3] = np.where((radius < 0.95) & ~notch, 1.0, 0.0)

    # Flat colours for the mushrooms (and the bulrush heads).
    def flat(box, colour, speckle=0.08, dots=None):
        rows, columns = region(box)
        height, width = rows.stop - rows.start, columns.stop - columns.start
        patch = np.array(colour)[None, None, :] * (1.0 - speckle + 2.0 * speckle * rng.random((height, width, 1)))
        if dots:
            yy, xx = np.mgrid[0:height, 0:width]
            for _ in range(dots):
                cy, cx, r = rng.integers(0, height), rng.integers(0, width), rng.uniform(3.0, 7.0)
                patch[(yy - cy) ** 2 + (xx - cx) ** 2 < r * r] = (0.9, 0.88, 0.8)
        image[rows, columns, :3] = np.clip(patch, 0.0, 1.0)
        image[rows, columns, 3] = 1.0

    flat(RED_CAP, (0.62, 0.07, 0.04), dots=42)
    flat(BROWN, (0.3, 0.17, 0.08), speckle=0.15)
    flat(PALE, (0.78, 0.74, 0.62))
    flat(YELLOW, (0.8, 0.55, 0.12))

    # Leaf colour under the see-through parts, so smaller mip levels do not darken the edges.
    solid = image[..., 3] > 0.5
    image[..., :3] = np.where(solid[..., None], image[..., :3], np.array((0.2, 0.28, 0.1), dtype=np.float32))

    WORK.mkdir(exist_ok=True)
    result = bpy.data.images.new("waterside_plants", SIZE, SIZE, alpha=True)
    result.pixels.foreach_set(image.reshape(-1))
    result.file_format = "PNG"
    result.alpha_mode = "STRAIGHT"
    result.filepath_raw = str(WORK / "waterside_plants.png")
    result.save()
    return result


def plant_material(image):
    mat = bpy.data.materials.new("waterside_plants")
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Roughness"].default_value = 0.7
    node = nodes.new("ShaderNodeTexImage")
    node.image = image
    links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
    return mat


# ------------------------------------------------------------------- pieces

class Builder:
    def __init__(self, name, seed):
        self.name = name
        self.rng = random.Random(seed)
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.verify()

    def quad(self, corners, box, flip=False):
        u0, v0, u1, v1 = box
        if flip:
            u0, u1 = u1, u0
        face = self.bm.faces.new([self.bm.verts.new(c) for c in corners])
        face.smooth = True
        for loop, coordinate in zip(face.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
            loop[self.uv].uv = coordinate
        return face

    def strip(self, root, heading, length, width, box, arch=0.0, segments=3, twist=0.0):
        """A blade growing from `root` along `heading`, arching over as gravity pulls it (arch: how far it bends)."""
        heading = heading.normalized()
        side = heading.cross(Vector((0.0, 0.0, 1.0)))
        side = side.normalized() if side.length > 0.01 else Vector((1.0, 0.0, 0.0))
        side = Matrix.Rotation(twist, 3, heading) @ side
        u0, v0, u1, v1 = box
        position = root.copy()
        previous = (self.bm.verts.new(position - side * width / 2.0), self.bm.verts.new(position + side * width / 2.0))
        for segment in range(1, segments + 1):
            t = segment / segments
            bent = (heading + Vector((0.0, 0.0, -arch * t * t * 2.0))).normalized()
            position = position + bent * (length / segments)
            current = (self.bm.verts.new(position - side * width / 2.0), self.bm.verts.new(position + side * width / 2.0))
            face = self.bm.faces.new((previous[0], previous[1], current[1], current[0]))
            face.smooth = True
            va, vb = v0 + (v1 - v0) * (segment - 1) / segments, v0 + (v1 - v0) * t
            for loop, coordinate in zip(face.loops, ((u0, va), (u1, va), (u1, vb), (u0, vb))):
                loop[self.uv].uv = coordinate
            previous = current
        return position

    def cylinder(self, bottom, top, radius_bottom, radius_top, box, sides=6):
        axis = (top - bottom).normalized()
        helper = Vector((1.0, 0.0, 0.0)) if abs(axis.x) < 0.9 else Vector((0.0, 1.0, 0.0))
        a = axis.cross(helper).normalized()
        b = axis.cross(a)
        u0, v0, u1, v1 = box
        lower = [self.bm.verts.new(bottom + (a * math.cos(math.tau * i / sides) + b * math.sin(math.tau * i / sides)) * radius_bottom)
                 for i in range(sides)]
        upper = [self.bm.verts.new(top + (a * math.cos(math.tau * i / sides) + b * math.sin(math.tau * i / sides)) * radius_top)
                 for i in range(sides)]
        for i in range(sides):
            j = (i + 1) % sides
            face = self.bm.faces.new((lower[i], lower[j], upper[j], upper[i]))
            face.smooth = True
            for loop, coordinate in zip(face.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                loop[self.uv].uv = (coordinate[0] * 0.8 + (u0 + u1) * 0.1, coordinate[1] * 0.8 + (v0 + v1) * 0.1)
        return upper

    def dome(self, centre, radius, height, box, sides=8, rings=3, droop=0.0, under=PALE):
        """A mushroom's cap: a dome over `centre`, its rim hanging `droop` below it, closed underneath."""
        u0, v0, u1, v1 = box
        um, vm = (u0 + u1) / 2.0, (v0 + v1) / 2.0
        ur, vr = (u1 - u0) * 0.45, (v1 - v0) * 0.45
        top = self.bm.verts.new(centre + Vector((0.0, 0.0, height)))
        levels = []
        for ring in range(1, rings + 1):
            t = ring / rings
            r = radius * math.sin(t * math.pi / 2.0)
            z = height * math.cos(t * math.pi / 2.0) - droop * t * t
            levels.append([(self.bm.verts.new(centre + Vector((r * math.cos(math.tau * i / sides), r * math.sin(math.tau * i / sides), z))),
                            (um + ur * t * math.cos(math.tau * i / sides), vm + vr * t * math.sin(math.tau * i / sides)))
                           for i in range(sides)])
        for i in range(sides):
            j = (i + 1) % sides
            face = self.bm.faces.new((top, levels[0][i][0], levels[0][j][0]))
            face.smooth = True
            for loop, coordinate in zip(face.loops, ((um, vm), levels[0][i][1], levels[0][j][1])):
                loop[self.uv].uv = coordinate
            for ring in range(rings - 1):
                face = self.bm.faces.new((levels[ring][i][0], levels[ring + 1][i][0], levels[ring + 1][j][0], levels[ring][j][0]))
                face.smooth = True
                for loop, coordinate in zip(face.loops, (levels[ring][i][1], levels[ring + 1][i][1], levels[ring + 1][j][1], levels[ring][j][1])):
                    loop[self.uv].uv = coordinate
        # The underside (gills), pale.
        pu0, pv0, pu1, pv1 = under
        under = self.bm.faces.new([vertex for vertex, _ in reversed(levels[-1])])
        for loop in under.loops:
            loop[self.uv].uv = ((pu0 + pu1) / 2.0, (pv0 + pv1) / 2.0)

    def finish(self, material):
        self.bm.normal_update()
        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        mesh.materials.append(material)
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        print(f"[export] {self.name}: {sum(len(p.vertices) - 2 for p in mesh.polygons)} triangles")
        return obj


def scatter_point(rng, radius):
    angle, distance = rng.uniform(0.0, math.tau), radius * math.sqrt(rng.random())
    return Vector((math.cos(angle) * distance, math.sin(angle) * distance, 0.0))


def upward(rng, lean):
    """A direction near straight up, leaning up to `lean` (radians) some way round."""
    angle, tilt = rng.uniform(0.0, math.tau), rng.uniform(0.0, lean)
    return Vector((math.cos(angle) * math.sin(tilt), math.sin(angle) * math.sin(tilt), math.cos(tilt)))


# ------------------------------------------------------------------- plants

def reeds(name, seed, material, stems, spread):
    b = Builder(name, seed)
    rng = b.rng
    for _ in range(stems):
        root = scatter_point(rng, spread) + Vector((0.0, 0.0, -0.05))
        height = rng.uniform(1.7, 2.6)
        direction = upward(rng, 0.12)
        tip = b.strip(root, direction, height, 0.035, STEM, arch=0.04, segments=3, twist=rng.uniform(0.0, math.pi))
        # Long leaves off the stem, each arching away.
        for leaf in range(rng.randint(3, 5)):
            at = root + direction * height * rng.uniform(0.25, 0.85)
            away = upward(rng, 0.2) + Vector((math.cos(leaf * 2.4 + seed), math.sin(leaf * 2.4 + seed), 0.0)) * rng.uniform(0.6, 1.1)
            b.strip(at, away, rng.uniform(0.35, 0.6), 0.045, DRY_BLADE if rng.random() < 0.25 else GREEN_BLADE, arch=0.5, segments=3)
        # The plume, drooping to one side.
        if rng.random() < 0.8:
            lean = (direction + Vector((rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5), 0.0))).normalized()
            side = lean.cross(Vector((0.0, 0.0, 1.0))).normalized() * 0.07
            length = rng.uniform(0.22, 0.34)
            b.quad((tip - side, tip + side, tip + side + lean * length, tip - side + lean * length), PLUME, flip=rng.random() < 0.5)
    return b.finish(material)


def cattails(name, seed, material, leaves, heads, spread):
    b = Builder(name, seed)
    rng = b.rng
    for _ in range(leaves):
        root = scatter_point(rng, spread) + Vector((0.0, 0.0, -0.05))
        b.strip(root, upward(rng, 0.3), rng.uniform(1.1, 1.8), 0.05, GREEN_BLADE if rng.random() < 0.8 else DRY_BLADE,
                arch=rng.uniform(0.05, 0.3), segments=4, twist=rng.uniform(0.0, math.pi))
    for _ in range(heads):
        root = scatter_point(rng, spread * 0.7) + Vector((0.0, 0.0, -0.05))
        direction = upward(rng, 0.08)
        height = rng.uniform(1.3, 1.8)
        neck = root + direction * (height - 0.2)
        b.cylinder(root, neck, 0.006, 0.005, PALE, sides=4)
        b.cylinder(neck, neck + direction * 0.17, 0.016, 0.014, BROWN, sides=6)   # The brown head...
        b.cylinder(neck + direction * 0.17, neck + direction * 0.26, 0.004, 0.002, PALE, sides=3)  # ...and the spike above it
    return b.finish(material)


def rush_tuft(name, seed, material, blades, spread, tall):
    b = Builder(name, seed)
    rng = b.rng
    for _ in range(blades):
        root = scatter_point(rng, spread) + Vector((0.0, 0.0, -0.03))
        b.strip(root, upward(rng, 0.55), rng.uniform(0.5, 1.0) * tall, 0.022, DARK_BLADE if rng.random() < 0.75 else DRY_BLADE,
                arch=rng.uniform(0.0, 0.35), segments=2, twist=rng.uniform(0.0, math.pi))
    return b.finish(material)


def lily_pads(name, seed, material, pads, spread, flowers):
    b = Builder(name, seed)
    rng = b.rng
    placed = []
    for _ in range(pads):
        for _ in range(20):
            centre = scatter_point(rng, spread)
            radius = rng.uniform(0.09, 0.17)
            if all((centre - other).length > radius + r + 0.01 for other, r in placed):
                break
        placed.append((centre, radius))
        turn = Matrix.Rotation(rng.uniform(0.0, math.tau), 3, "Z")
        height = 0.006 + 0.004 * rng.random()
        corners = [centre + turn @ Vector((x * radius, y * radius, 0.0)) + Vector((0.0, 0.0, height))
                   for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        b.quad(corners, LILY_PAD)
    for _ in range(flowers):
        centre = scatter_point(rng, spread * 0.7) + Vector((0.0, 0.0, 0.02))
        # A white water lily: two rings of petals round a yellow middle.
        for ring, (count, reach, lift) in enumerate(((7, 0.06, 0.035), (6, 0.04, 0.05))):
            for petal in range(count):
                angle = math.tau * petal / count + ring * 0.4
                out = Vector((math.cos(angle), math.sin(angle), 0.0))
                side = Vector((-out.y, out.x, 0.0)) * 0.014
                tip = centre + out * reach + Vector((0.0, 0.0, lift))
                b.quad((centre - side, centre + side, tip + side * 0.3, tip - side * 0.3), PALE)
        b.cylinder(centre, centre + Vector((0.0, 0.0, 0.02)), 0.012, 0.008, YELLOW, sides=5)
    return b.finish(material)


def mushrooms(name, seed, material, count, spread, cap, cap_radius, cap_height, stem_height, stem_radius, droop=0.0, stem=PALE, under=PALE):
    b = Builder(name, seed)
    rng = b.rng
    for _ in range(count):
        root = scatter_point(rng, spread) + Vector((0.0, 0.0, -0.01))
        scale = rng.uniform(0.6, 1.15)
        direction = upward(rng, 0.25)
        top = root + direction * stem_height * scale
        b.cylinder(root, top, stem_radius * scale * 1.25, stem_radius * scale, stem, sides=6)
        b.dome(top - Vector((0.0, 0.0, 0.004)), cap_radius * scale, cap_height * scale, cap, sides=8, rings=3, droop=droop * scale, under=under)
    return b.finish(material)


def build():
    clear_scene()
    material = plant_material(paint_texture())
    reeds("reeds_a", 1, material, stems=22, spread=0.45)
    reeds("reeds_b", 2, material, stems=34, spread=0.7)
    reeds("reeds_c", 3, material, stems=14, spread=0.3)
    cattails("cattails_a", 11, material, leaves=26, heads=5, spread=0.4)
    cattails("cattails_b", 12, material, leaves=16, heads=3, spread=0.28)
    rush_tuft("rush_tuft_a", 21, material, blades=60, spread=0.22, tall=0.8)
    rush_tuft("rush_tuft_b", 22, material, blades=45, spread=0.18, tall=0.55)
    rush_tuft("rush_tuft_c", 23, material, blades=80, spread=0.3, tall=0.7)
    lily_pads("lily_pads_a", 31, material, pads=11, spread=0.8, flowers=1)
    lily_pads("lily_pads_b", 32, material, pads=7, spread=0.55, flowers=0)
    mushrooms("mushrooms_bolete", 41, material, count=3, spread=0.16, cap=BROWN, cap_radius=0.05, cap_height=0.03,
              stem_height=0.07, stem_radius=0.014)
    mushrooms("mushrooms_fly_agaric", 42, material, count=3, spread=0.2, cap=RED_CAP, cap_radius=0.06, cap_height=0.028,
              stem_height=0.1, stem_radius=0.01, droop=0.01)
    mushrooms("mushrooms_chanterelle", 43, material, count=6, spread=0.14, cap=YELLOW, cap_radius=0.028, cap_height=0.006,
              stem_height=0.04, stem_radius=0.007, droop=-0.012, stem=YELLOW, under=YELLOW)


if __name__ in ("__build__", "__main__"):
    build()
