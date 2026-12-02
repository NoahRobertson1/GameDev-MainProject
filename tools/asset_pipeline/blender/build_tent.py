"""Builds an abandoned ridge tent and a rucksack (small found places in the
sample region, such as data/locations/tent_camp.json) for export_model.py
to export (the "tent" entry in assets.json).

An old two-man canvas tent: two sloping sides over a ridge pole on two
uprights, a closed back, a groundsheet, one front flap hanging and the
other thrown back over the side, pegs at the corners, and a bedroll left
inside.

Laid out in game coordinates (metres, y up, +Z towards the open front) with
the origin on the ground under the middle of the tent:

    footprint 1.7 x 2.3 m, ridge 1.25 m high.

Objects named "rucksack_body_*" and "rucksack_lid_*" make the rucksack, a
container: the body stands with its origin on the ground under its middle
(0.42 wide, 0.44 high, 0.24 deep), and the flap is its lid.

Uses build_farmhouse.py's helpers. Runs inside Blender with TEXTURES set to
the folder holding the AmbientCG downloads (assets_src/ambientcg).
"""

import importlib.util
import math
from pathlib import Path


def load_farmhouse_helpers():
    spec = importlib.util.spec_from_file_location("build_farmhouse", Path(__file__).with_name("build_farmhouse.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


house = load_farmhouse_helpers()
house.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
box, solid, material = house.box, house.solid, house.material

HALF_W = 0.85    # Half the width at the ground
HALF_L = 1.15    # Half the length
RIDGE = 1.25
CLOTH = 0.018


def slab(name, p0, p1, p3, thickness, mat):
    """A thin sheet: the corner p0, the corners next to it p1 and p3, made
    `thickness` thick towards (p1 - p0) x (p3 - p0)."""
    u = [p1[i] - p0[i] for i in range(3)]
    v = [p3[i] - p0[i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    length = math.sqrt(sum(c * c for c in n))
    n = [c / length * thickness for c in n]
    p2 = [p1[i] + v[i] for i in range(3)]
    bottom = [tuple(p0), tuple(p1), tuple(p2), tuple(p3)]
    return solid(name, bottom + [tuple(p[i] + n[i] for i in range(3)) for p in bottom], mat)


def build_tent():
    canvas = material("tent_canvas", "Fabric061", 0.7, tint=(0.72, 0.68, 0.5))      # Faded khaki
    stained = material("tent_canvas_dark", "Fabric061", 0.7, tint=(0.6, 0.57, 0.43))
    sheet = material("tent_groundsheet", "Fabric061", 0.5, tint=(0.2, 0.22, 0.18))
    wood = material("tent_wood", "Planks037A", 1.0, tint=(0.5, 0.45, 0.38))
    blanket = material("tent_blanket", "Fabric061", 0.4, tint=(0.4, 0.33, 0.3))

    z0, z1 = -HALF_L, HALF_L
    # The two sides, from the ridge down to the ground (the left one sags a little lower at the front).
    slab("side_right", (0.0, RIDGE, z1), (HALF_W, 0.0, z1), (0.0, RIDGE, z0), CLOTH, canvas)
    slab("side_left", (-HALF_W, 0.0, z1), (0.0, RIDGE, z1), (-HALF_W, 0.0, z0), CLOTH, canvas)
    # The back, closed.
    solid("back", [(-HALF_W + 0.02, 0.0, z0), (HALF_W - 0.02, 0.0, z0), (0.02, RIDGE - 0.02, z0), (-0.02, RIDGE - 0.02, z0),
                   (-HALF_W + 0.02, 0.0, z0 + CLOTH), (HALF_W - 0.02, 0.0, z0 + CLOTH), (0.02, RIDGE - 0.02, z0 + CLOTH),
                   (-0.02, RIDGE - 0.02, z0 + CLOTH)], stained)
    # The front: the left flap hangs shut, the right one is thrown back over its side.
    solid("flap_left", [(-HALF_W + 0.02, 0.0, z1 - CLOTH), (-0.04, 0.0, z1 - CLOTH), (-0.01, RIDGE - 0.03, z1 - CLOTH),
                        (-0.03, RIDGE - 0.03, z1 - CLOTH),
                        (-HALF_W + 0.02, 0.0, z1), (-0.04, 0.0, z1), (-0.01, RIDGE - 0.03, z1), (-0.03, RIDGE - 0.03, z1)], stained)
    slab("flap_right", (0.06, RIDGE - 0.02, z1 - 0.02), (HALF_W * 0.82 + 0.05, RIDGE * 0.18 + 0.03, z1 - 0.02),
         (0.1, RIDGE - 0.08, z1 - 0.75), CLOTH, stained)

    # Poles: two uprights and the ridge between them, standing a little proud at each end.
    for name, z in (("front", z1 - 0.03), ("back", z0 + 0.03)):
        box(f"pole_{name}", -0.02, 0.02, 0.0, RIDGE + 0.06, z - 0.02, z + 0.02, wood)
    box("pole_ridge", -0.018, 0.018, RIDGE - 0.03, RIDGE + 0.006, z0 - 0.06, z1 + 0.06, wood)
    # Pegs at the corners and the middle of each side.
    for x in (-HALF_W - 0.05, HALF_W + 0.02):
        for z in (z0 + 0.05, 0.0, z1 - 0.08):
            box(f"peg_{x:+.1f}_{z:+.1f}", x, x + 0.03, 0.0, 0.12, z, z + 0.03, wood)

    # Groundsheet, and what was left inside: a blanket spread out and a bedroll at the back.
    box("groundsheet", -HALF_W + 0.06, HALF_W - 0.06, 0.0, 0.012, z0 + 0.04, z1 + 0.25, sheet)
    box("blanket", -HALF_W + 0.18, -0.05, 0.012, 0.05, z0 + 0.25, z1 - 0.35, blanket)
    box("bedroll", 0.08, HALF_W - 0.3, 0.012, 0.21, z0 + 0.12, z0 + 0.36, canvas)
    box("bedroll_strap_a", 0.16, 0.19, 0.01, 0.216, z0 + 0.115, z0 + 0.365, wood)
    box("bedroll_strap_b", 0.4, 0.43, 0.01, 0.216, z0 + 0.115, z0 + 0.365, wood)


def build_rucksack():
    """The body ("rucksack_body_*") and its flap ("rucksack_lid_*": a container's
    lid, its origin the hinge on the body's top back edge, lying towards +Z)."""
    canvas = material("rucksack_canvas", "Fabric061", 0.35, tint=(0.36, 0.38, 0.26))
    leather = material("rucksack_leather", "Planks037A", 0.6, tint=(0.3, 0.2, 0.13))
    box("rucksack_body_sack", -0.2, 0.2, 0.0, 0.44, -0.12, 0.1, canvas)
    box("rucksack_body_pocket", -0.14, 0.14, 0.04, 0.24, 0.1, 0.14, canvas)
    # Shoulder straps down the back.
    for x in (-0.15, 0.11):
        box(f"rucksack_body_shoulder_{x:+.2f}", x, x + 0.04, 0.03, 0.44, -0.135, -0.12, leather)
    # The flap over the top and down the front, and its two straps.
    box("rucksack_lid_top", -0.21, 0.21, 0.0, 0.05, -0.01, 0.235, canvas)
    box("rucksack_lid_front", -0.19, 0.19, -0.17, 0.02, 0.22, 0.245, canvas)
    for x in (-0.1, 0.07):
        box(f"rucksack_lid_strap_{x:+.2f}", x, x + 0.03, -0.24, 0.03, 0.245, 0.253, leather)


def build():
    house.clear_scene()
    build_tent()
    build_rucksack()


# export_model.py runs this script as __build__.
if __name__ == "__build__":
    build()
