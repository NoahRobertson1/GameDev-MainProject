"""Builds the knife, for export_model.py to export (the "knife" entry in
assets.json): a plain Soviet scout's knife of the NR-40 pattern. 263 mm
overall, a 152 mm single-edged clip-point blade 22 mm wide, a small S-shaped
guard and a dark stained wooden grip. Textured by baking, as the rifle is
(build_rifle.py, whose helpers it uses).

Laid out in game coordinates in metres: the origin is the middle of the
grip, the blade points along -Z and its edge is down (-Y). Runs inside
Blender. Set BAKE = False to keep the procedural materials.
"""

import importlib.util
import math
from pathlib import Path

import bmesh
from mathutils import Vector

BAKE = globals().get("BAKE", True)
ATLAS = 1024

GRIP_FRONT = -0.0525   # The grip is 105 mm long, its middle at the origin
GRIP_BACK = 0.0525
GUARD = 0.0036         # Thickness of the guard, in front of the grip
BLADE_BACK = GRIP_FRONT - GUARD
TIP = BLADE_BACK - 0.152
BLADE_HALF = 0.011     # 22 mm from spine to edge
SPINE = 0.0028         # Thickness at the spine
TIP_HEIGHT = 0.0025    # The point sits a little above the middle


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()
rifle.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
rifle.BAKE = BAKE


def grip_material():
    """Wood stained nearly black, the stain rubbed through to brown where the hand wears it."""
    mat, g = rifle.new_material("knife_grip")
    uv = g.node("ShaderNodeUVMap", uv_map="grain").outputs["UV"]
    wood = rifle.wood_image(g, "Color", uv, False).outputs["Color"]
    colour = g.node("ShaderNodeHueSaturation", {"Color": wood, "Value": 0.22, "Saturation": 0.6}).outputs["Color"]
    worn = g.math("MULTIPLY", g.edges(0.003, 6.0), g.remap(g.noise(50.0, 3.0), 0.35, 0.7), clamp=True)
    patches = g.remap(g.noise(18.0, 3.0), 0.5, 0.75)
    rubbed = g.math("MAXIMUM", worn, g.math("MULTIPLY", patches, 0.6))
    colour = g.mix_color(g.math("MULTIPLY", rubbed, 0.7), colour,
                         g.node("ShaderNodeHueSaturation", {"Color": wood, "Value": 0.8, "Saturation": 0.9}).outputs["Color"])
    grime = g.remap(g.crevices(0.006), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.6), colour, (0.012, 0.009, 0.007))
    roughness = g.remap(rifle.wood_image(g, "Roughness", uv, True).outputs["Color"], 0.0, 1.0, 0.45, 0.7)
    roughness = g.mix_float(rubbed, roughness, 0.8)
    normal = g.node("ShaderNodeNormalMap", {"Color": rifle.wood_image(g, "NormalGL", uv, True).outputs["Color"], "Strength": 0.6},
                    uv_map="grain").outputs["Normal"]
    normal = g.node("ShaderNodeBevel", {"Radius": 0.0006, "Normal": normal}, samples=8).outputs["Normal"]
    dents = g.remap(g.noise(110.0, 2.0), 0.62, 0.72, 0.0, -1.0)
    normal = g.node("ShaderNodeBump", {"Height": dents, "Strength": 0.5, "Distance": 0.0004, "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, 0.0, normal)
    return mat


def blade(mat):
    """The blade: flat sides from the spine to halfway, then ground to the
    edge; the spine drops in a clip to the point and the edge sweeps up to it."""
    stations = 40
    clip_start = TIP + 0.058
    belly_start = TIP + 0.045
    bm = bmesh.new()
    rings = []
    for i in range(stations + 1):
        t = i / stations
        z = BLADE_BACK + (TIP - BLADE_BACK) * (1.0 - (1.0 - t) ** 1.6)  # Closer stations towards the point
        spine = BLADE_HALF
        if z < clip_start:
            spine = BLADE_HALF - (BLADE_HALF - TIP_HEIGHT) * ((clip_start - z) / (clip_start - TIP)) ** 1.25
        edge = -BLADE_HALF
        if z < belly_start:
            edge = -BLADE_HALF + (BLADE_HALF + TIP_HEIGHT) * ((belly_start - z) / (belly_start - TIP)) ** 2.0
        height = max(spine - edge, 1e-5)
        thickness = SPINE * min(1.0, 0.25 + 0.75 * height / (2.0 * BLADE_HALF)) * min(1.0, (z - TIP) / 0.012 + 0.05)
        grind = edge + height * 0.5
        half = thickness * 0.5
        # Round the cross-section: spine (flat), flats, the grind, the edge.
        points = [(-half, spine), (half, spine), (half, grind), (0.0, edge), (-half, grind)]
        rings.append([bm.verts.new(rifle.to_blender((x, y, z))) for x, y in points])
    for a, b in zip(rings, rings[1:]):
        for k in range(5):
            m = (k + 1) % 5
            bm.faces.new([a[k], a[m], b[m], b[k]])
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    obj = rifle.link("knife_blade", bm, [mat])
    return rifle.finish(obj, 25.0)


def build():
    rifle.clear_scene()
    steel = rifle.steel_material("blade_steel", (0.52, 0.52, 0.51), (0.40, 0.40, 0.40), 0.36, 0.0, 0.00015)
    dark = rifle.steel_material("guard_steel", (0.060, 0.062, 0.068), (0.075, 0.066, 0.064), 0.55, 1.0, 0.0003)
    wood = grip_material()
    parts = [blade(steel)]

    # The guard: an S, its upper arm bent towards the blade and its lower towards the hand.
    path = rifle.smooth_path([(0.0, 0.0245, GRIP_FRONT - 0.0105), (0.0, 0.0200, GRIP_FRONT - 0.0050), (0.0, 0.0120, GRIP_FRONT - GUARD * 0.5),
                              (0.0, 0.0, GRIP_FRONT - GUARD * 0.5), (0.0, -0.0120, GRIP_FRONT - GUARD * 0.5),
                              (0.0, -0.0200, GRIP_FRONT + 0.0015), (0.0, -0.0245, GRIP_FRONT + 0.0070)], 6)
    section = rifle.rounded([(-GUARD * 0.5, -0.0058), (GUARD * 0.5, -0.0058), (GUARD * 0.5, 0.0058), (-GUARD * 0.5, 0.0058)], 0.0012, 3)
    n = len(path)
    scales = [(0.75 + 0.25 * math.sin(math.pi * k / (n - 1)), 0.55 + 0.45 * math.sin(math.pi * k / (n - 1))) for k in range(n)]
    parts.append(rifle.sweep("knife_guard", path, section, dark, scales=scales))

    # The grip: an oval swelling towards the middle, dropping a little at the butt to hook the little finger.
    curve = rifle.section_curve([
        (GRIP_FRONT, 0.0105, -0.0108, 0.0074, 2.3, 2.3),
        (-0.0300, 0.0116, -0.0120, 0.0086, 2.3, 2.3),
        (0.0000, 0.0124, -0.0130, 0.0094, 2.3, 2.3),
        (0.0300, 0.0120, -0.0128, 0.0090, 2.3, 2.3),
        (0.0460, 0.0114, -0.0138, 0.0084, 2.3, 2.3),
        (GRIP_BACK, 0.0098, -0.0132, 0.0070, 2.3, 2.3)])
    zs = [GRIP_FRONT + (GRIP_BACK - GRIP_FRONT) * k / 14 for k in range(15)]
    grip = rifle.loft("knife_grip", [curve(z) for z in zs], wood, segments=28)
    parts.append(grip)
    # The tang's end, peened over a washer at the butt.
    parts.append(rifle.lathe("knife_tang_nut", [(0.0, 0.0), (0.0, 0.0042), (0.0010, 0.0042), (0.0016, 0.0030), (0.0026, 0.0026), (0.0030, 0.0)],
                             [dark], origin=(0.0, -0.0015, GRIP_BACK - 0.0002), axis=(0.0, 0.0, 1.0), segments=20))
    if BAKE:
        rifle.ATLASES["knife"] = ATLAS
        rifle.bake({"knife": parts})


if __name__ == "__build__":
    build()
