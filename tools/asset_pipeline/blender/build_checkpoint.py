"""Builds the roadside checkpoint (data/locations/checkpoint.json) for
export_model.py to export (the "checkpoint" entry in assets.json).

One model holds everything that never moves: the barrier (its arm stuck
half-way up), the guard's booth, concrete blocks set as a chicane, two
sandbagged positions, an army tent with its groundsheet and a trestle
table, a floodlight mast, signs, a brazier and benches, drums and crates.

Game coordinates (metres, y up): the origin is on the middle of the road
where the barrier crosses it, and the road runs along Z (the location is
placed on the road, turned to its direction).

    barrier    posts at x = -3.3 (the pivot) and x = 3.3
    booth      x -6.8..-4.4, z -0.6..1.8: floor 0.12 m up, steel walls 0.08 m
               thick, 2.4 m high; its doorway (0.9 x 2.0 m) faces the road
    blocks     across the lanes at z = 7 and 11, and at z = -7 and -11
    sandbags   one position right of the road (x 4.2..7.2, z 2.4..4.5)
               facing +Z, one left of it (x -7.6..-4.6, z -6.2..-4.0) facing -Z
    tent       x 7..12, z -6..-2, its open end towards the road

What is solid is the invisible boxes in the location file; run with
PLACES_COLLIDERS set to write them out (see places.py).
"""

import importlib.util
import math
from pathlib import Path


def _load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


P = _load("places")

JERSEY = [(-0.3, 0.0), (0.3, 0.0), (0.3, 0.2), (0.12, 0.45), (0.08, 0.8), (-0.08, 0.8), (-0.12, 0.45), (-0.3, 0.2)]


def block(mat, length=2.5):
    """A concrete road barrier lying along X, centred on the origin."""
    with P.at(yaw=90.0):
        P.prism(JERSEY, -length / 2, length / 2, mat, "block")
    P.hit(-length / 2, length / 2, 0.0, 0.8, -0.3, 0.3, "rock")


def build_checkpoint():
    concrete = P.tex("cp_concrete", "Concrete034", 2.0, size=512)
    paint = P.tex("cp_paint", "PaintedMetal006", 1.5, tint=(0.62, 0.66, 0.42), size=512)  # Towards olive
    rust = P.tex("cp_rust", "Rust004", 1.5, size=512)
    wood = P.tex("cp_wood", "Planks037A", 1.5, size=512)
    sandbag = P.tex("cp_sandbag", "Fabric061", 0.6, tint=(0.66, 0.58, 0.42), size=512)
    canvas = P.tex("cp_canvas", "Fabric061", 0.8, tint=(0.36, 0.38, 0.26), size=512)
    white = P.flat("cp_white", (0.76, 0.75, 0.7))
    red = P.flat("cp_red", (0.55, 0.12, 0.1))
    dark = P.flat("cp_dark", (0.07, 0.07, 0.07), 0.5)
    steel = P.flat("cp_steel", (0.33, 0.34, 0.35), 0.45)
    olive = P.flat("cp_olive", (0.2, 0.23, 0.15), 0.55)
    glass = P.flat("cp_glass", (0.2, 0.25, 0.25), 0.15)
    paper = P.flat("cp_paper", (0.72, 0.7, 0.62), 0.9)
    yellow = P.flat("cp_yellow", (0.66, 0.55, 0.14))

    # ---- The barrier: a pivot post with a counterweight, the arm stuck half-way up, a rest post.
    with P.collide("The barrier's posts"):
        with P.at((-3.3, 0.0, 0.0)):
            for z in (-0.14, 0.08):
                P.box(-0.06, 0.06, 0.0, 1.15, z, z + 0.06, rust, "barrier_post")
            P.box(-0.25, 0.25, 0.0, 0.1, -0.25, 0.25, concrete, "barrier_foot")
            P.hit(-0.1, 0.1, 0.0, 1.15, -0.15, 0.15, "metal")
            with P.at((0.0, 1.0, 0.0), roll=38.0):
                P.box(-1.1, 0.0, -0.05, 0.05, -0.05, 0.05, rust, "barrier_arm")
                P.box(-1.2, -0.7, -0.2, 0.2, -0.12, 0.12, concrete, "barrier_weight")
                for i in range(13):
                    P.box(i * 0.5, i * 0.5 + 0.5, -0.05, 0.05, -0.05, 0.05, red if i % 2 == 0 else white, "barrier_arm")
        with P.at((3.3, 0.0, 0.0)):
            P.box(-0.05, 0.05, 0.0, 1.0, -0.05, 0.05, rust, "barrier_rest", "metal")
            P.box(-0.05, 0.05, 1.0, 1.12, -0.12, -0.06, rust, "barrier_rest")
            P.box(-0.05, 0.05, 1.0, 1.12, 0.06, 0.12, rust, "barrier_rest")
    # Drums either side of the road, painted in bands, weighted with rubble.
    drum_white = P.tex("cp_drum", "Rust004", 1.2, tint=(0.8, 0.78, 0.72), size=512)
    with P.collide("Drums by the barrier, blocks across the lanes"):
        for x, z in ((3.9, 0.5), (4.0, -0.3), (-3.95, -0.7)):
            with P.at((x, 0.0, z)):
                P.oil_drum(drum_white, red)
                P.hit(-0.29, 0.29, 0.0, 0.88, -0.29, 0.29, "metal")
        # The chicane: traffic had to weave between these.
        for x, z, yaw in ((1.35, 7.0, 0.0), (-1.35, 11.0, 4.0), (-1.35, -7.0, 0.0), (1.35, -11.0, -5.0), (4.3, 9.0, 86.0), (-4.3, -9.0, 92.0)):
            with P.at((x, 0.0, z), yaw=yaw):
                block(concrete)
        # One block knocked over on the verge.
        with P.at((-4.6, 0.3, 13.2), yaw=30.0, roll=90.0):
            with P.at(yaw=90.0):
                P.prism(JERSEY, -1.25, 1.25, concrete, "block")
        with P.at((-4.6, 0.0, 13.2), yaw=30.0):
            P.hit(-1.25, 1.25, 0.0, 0.6, -0.5, 0.4, "rock")

    # ---- The guard's booth.
    floor = 0.12
    with P.collide("The booth: floor, walls (its doorway and windows open)"):
        P.box(-6.9, -4.3, 0.0, floor, -0.7, 1.9, concrete, "booth_base")
        P.hit(-6.9, -4.3, 0.0, floor, -0.7, 1.9, "rock")
        # Road side: the doorway, then a window.
        P.wall(-4.44, -0.6, -4.44, 1.8, floor, 2.4, 0.08, paint, [(0.2, 1.1, floor, floor + 2.0), (1.3, 2.2, floor + 1.0, floor + 1.9)], material="metal")
        P.wall(-6.76, -0.6, -6.76, 1.8, floor, 2.4, 0.08, paint, material="metal")
        P.wall(-6.8, 1.76, -4.4, 1.76, floor, 2.4, 0.08, paint, [(0.5, 1.9, floor + 1.0, floor + 1.9)], material="metal")
        P.wall(-6.8, -0.56, -4.4, -0.56, floor, 2.4, 0.08, paint, [(0.5, 1.9, floor + 1.0, floor + 1.9)], material="metal")
    P.box(-7.0, -4.2, 2.4, 2.48, -0.8, 2.0, rust, "booth_roof")
    P.box(-4.2, -3.7, 2.4, 2.44, -0.8, 2.0, rust, "booth_eave")
    P.box(-4.5, -4.38, floor + 0.96, floor + 1.0, 0.7, 1.6, steel, "booth_sill")
    P.box(-4.36, -4.34, floor + 1.0, floor + 1.5, 0.75, 1.2, glass, "booth_pane")
    with P.collide("In the booth: the desk"):
        P.box(-6.72, -6.2, floor + 0.74, floor + 0.78, -0.5, 1.7, wood, "booth_desk")
        P.box(-6.72, -6.2, floor, floor + 0.74, 1.64, 1.7, wood, "booth_desk")
        P.box(-6.72, -6.2, floor, floor + 0.74, -0.5, -0.44, wood, "booth_desk")
        P.hit(-6.72, -6.2, floor, floor + 0.78, -0.5, 1.7)
    P.box(-6.6, -6.3, floor + 0.78, floor + 0.98, 0.9, 1.4, olive, "radio")
    P.box(-6.3, -6.295, floor + 0.82, floor + 0.94, 0.95, 1.2, dark, "radio_face")
    P.cyl((-6.5, floor + 0.98, 1.3), 0.006, 0.7, steel, 4, name="radio_aerial")
    P.box(-6.55, -6.3, floor + 0.78, floor + 0.8, 0.1, 0.5, paper, "log_book")
    with P.at((-5.5, floor, 0.2), yaw=25.0):
        P.cyl((0.0, 0.42, 0.0), 0.17, 0.04, wood, 8, name="stool")
        for a in range(3):
            angle = a * 2.094
            P.cyl((0.12 * math.cos(angle), 0.0, 0.12 * math.sin(angle)), 0.015, 0.42, steel, 5, name="stool")
    P.box(-6.755, -6.75, floor + 1.2, floor + 1.9, 0.2, 1.2, paper, "wall_map")

    # ---- Sandbagged positions.
    with P.collide("Sandbags: the position right of the road"):
        with P.at((4.2, 0.0, 4.5)):
            P.sandbag_wall(sandbag, 3.0, 5)
            P.hit(0.0, 3.0, 0.0, 0.97, -0.27, 0.27, "dirt")
        with P.at((4.2, 0.0, 4.2), yaw=90.0):
            P.sandbag_wall(sandbag, 1.8, 4)
            P.hit(0.0, 1.8, 0.0, 0.78, -0.27, 0.27, "dirt")
        with P.at((7.2, 0.0, 4.2), yaw=90.0):
            P.sandbag_wall(sandbag, 1.8, 4)
            P.hit(0.0, 1.8, 0.0, 0.78, -0.27, 0.27, "dirt")
    with P.collide("Sandbags: the position left of the road"):
        with P.at((-7.6, 0.0, -6.2)):
            P.sandbag_wall(sandbag, 3.0, 5)
            P.hit(0.0, 3.0, 0.0, 0.97, -0.27, 0.27, "dirt")
        with P.at((-7.6, 0.0, -4.1), yaw=90.0):
            P.sandbag_wall(sandbag, 1.8, 4)
            P.hit(0.0, 1.8, 0.0, 0.78, -0.27, 0.27, "dirt")
        with P.at((-4.6, 0.0, -4.1), yaw=90.0):
            P.sandbag_wall(sandbag, 1.8, 4)
            P.hit(0.0, 1.8, 0.0, 0.78, -0.27, 0.27, "dirt")
    # A plank firing step and an ammunition box in each.
    P.box(4.7, 6.7, 0.0, 0.12, 3.7, 4.1, wood, "fire_step")
    P.box(-7.1, -5.1, 0.0, 0.12, -5.8, -5.4, wood, "fire_step")
    with P.at((6.4, 0.0, 3.2), yaw=20.0):
        P.crate(wood, rust, (0.6, 0.3, 0.35))
    with P.at((-5.3, 0.0, -4.8), yaw=-15.0):
        P.crate(wood, rust, (0.6, 0.3, 0.35))

    # ---- The tent: canvas over a ridge pole, its end towards the road tied open.
    with P.collide("The tent's walls (its end towards the road open)"):
        with P.at((9.5, 0.0, -4.0)):
            P.box(-2.5, 2.5, 0.0, 0.02, -2.0, 2.0, canvas, "groundsheet")
            for side in (-1.0, 1.0):
                z = side * 2.0
                P.box(-2.5, 2.5, 0.0, 1.2, min(z, z - side * 0.03), max(z, z - side * 0.03), canvas, "tent_wall")
                P.hit(-2.5, 2.5, 0.0, 1.2, min(z, z - side * 0.05), max(z, z - side * 0.05))
                # The roof's slope on this side.
                low, high = (-2.6, 1.15, side * 2.1), (-2.6, 2.6, 0.0)
                corners = [(-2.6, 1.15, side * 2.1), (2.6, 1.15, side * 2.1), (2.6, 2.6, 0.0), (-2.6, 2.6, 0.0)]
                if side < 0:
                    corners = [corners[3], corners[2], corners[1], corners[0]]
                P.solid(corners + [(x, y + 0.03, z2) for x, y, z2 in corners], canvas, "tent_roof")
            # The back end, closed; the front's flaps tied back to the corner poles.
            P.prism([(-2.0, 0.0), (2.0, 0.0), (2.0, 1.2), (0.0, 2.6), (-2.0, 1.2)], 2.47, 2.5, canvas, "tent_end", plane="zy")
            P.hit(2.45, 2.5, 0.0, 2.4, -2.0, 2.0)
            for side in (-1.0, 1.0):
                P.prism([(side * 2.0, 0.0), (side * 1.25, 0.0), (side * 1.25, 1.75), (side * 2.0, 1.2)], -2.5, -2.47, canvas, "tent_flap", plane="zy")
                P.hit(-2.5, -2.45, 0.0, 1.7, min(side * 2.0, side * 1.25), max(side * 2.0, side * 1.25))
            P.cyl((-2.55, 2.58, 0.0), 0.035, 5.1, wood, 6, axis="x", name="tent_ridge")
            for x in (-2.5, 2.5):
                P.cyl((x, 0.0, 0.0), 0.04, 2.6, wood, 6, name="tent_pole")
            for x in (-2.5, 0.0, 2.5):
                for side in (-1.0, 1.0):
                    P.cyl((x, 0.0, side * 2.0), 0.025, 1.2, wood, 5, name="tent_pole")
                    with P.at((x, 1.2, side * 2.05), pitch=side * 50.0):
                        P.cyl((0.0, -1.55, 0.0), 0.006, 1.55, dark, 4, name="tent_rope")
            # Inside: a crate for a table with a lamp on it.
            with P.at((1.6, 0.02, 0.0), yaw=8.0):
                P.crate(wood, rust, (0.8, 0.5, 0.5))
                P.hit(-0.4, 0.4, 0.0, 0.5, -0.25, 0.25)
                P.cyl((0.1, 0.5, 0.05), 0.05, 0.05, rust, 8, name="lamp")
                P.cyl((0.1, 0.55, 0.05), 0.035, 0.12, glass, 8, name="lamp")
                P.cyl((0.1, 0.67, 0.05), 0.045, 0.03, rust, 8, name="lamp")

    # ---- A trestle table and benches by a brazier, between the tent and the road.
    with P.collide("The table, benches and brazier"):
        with P.at((5.6, 0.0, -2.2), yaw=12.0):
            P.box(-1.0, 1.0, 0.72, 0.76, -0.4, 0.4, wood, "table")
            for x in (-0.8, 0.8):
                P.box(x - 0.03, x + 0.03, 0.0, 0.72, -0.35, 0.35, wood, "table")
            P.hit(-1.0, 1.0, 0.0, 0.76, -0.4, 0.4)
            for x, z in ((-0.5, 0.1), (0.3, -0.15), (0.6, 0.2)):
                P.cyl((x, 0.76, z), 0.04, 0.09, olive if x < 0.5 else white, 8, name="mug")
            P.box(-0.2, 0.15, 0.76, 0.765, -0.3, 0.0, paper, "papers")
            for z in (-0.75, 0.75):
                P.box(-0.9, 0.9, 0.4, 0.44, z - 0.12, z + 0.12, wood, "bench")
                for x in (-0.75, 0.75):
                    P.box(x - 0.03, x + 0.03, 0.0, 0.4, z - 0.1, z + 0.1, wood, "bench")
                P.hit(-0.9, 0.9, 0.0, 0.44, z - 0.12, z + 0.12)
        with P.at((5.0, 0.0, -4.6)):
            P.cyl((0.0, 0.0, 0.0), 0.29, 0.7, P.tex("cp_char", "Rust004", 1.2, tint=(0.3, 0.27, 0.25), size=512), 12, name="brazier", caps=False)
            P.cyl((0.0, 0.5, 0.0), 0.27, 0.02, dark, 12, name="brazier_ash")
            for a in range(4):
                P.box(0.3 * math.cos(a * 1.57) - 0.03, 0.3 * math.cos(a * 1.57) + 0.03, 0.2, 0.3,
                      0.3 * math.sin(a * 1.57) - 0.03, 0.3 * math.sin(a * 1.57) + 0.03, dark, "brazier_hole")
            P.hit(-0.29, 0.29, 0.0, 0.7, -0.29, 0.29, "metal")
        # Firewood stacked beside it.
        for i in range(7):
            with P.at((5.9 + (i % 4) * 0.13, 0.06 + (i // 4) * 0.12, -5.0), yaw=4.0 * (i % 3)):
                P.cyl((0.0, 0.0, -0.25), 0.06, 0.5, wood, 6, axis="z", name="firewood")

    # ---- The floodlight mast, with a cable back to the generator's place, and signs.
    with P.collide("The floodlight mast and the signs"):
        with P.at((-4.0, 0.0, 3.6)):
            P.cyl((0.0, 0.0, 0.0), 0.06, 5.0, rust, 8, name="mast")
            P.box(-0.3, 0.3, 0.0, 0.08, -0.3, 0.3, concrete, "mast_foot")
            P.box(-0.5, 0.5, 4.9, 4.96, -0.04, 0.04, rust, "mast_bar")
            for x in (-0.4, 0.4):
                with P.at((x, 4.75, 0.08), pitch=30.0):
                    P.box(-0.16, 0.16, -0.12, 0.12, 0.0, 0.14, steel, "floodlight")
                    P.box(-0.14, 0.14, -0.1, 0.1, 0.14, 0.145, white, "floodlight_glass")
            P.hit(-0.08, 0.08, 0.0, 5.0, -0.08, 0.08, "metal")
        P.box(-6.9, -4.05, 0.0, 0.02, 2.5, 2.54, dark, "cable")
        P.box(-4.05, -4.0, 0.0, 0.02, 2.5, 3.6, dark, "cable")
        # STOP, facing up the road each way.
        for x, z, yaw in ((3.4, 14.0, 0.0), (-3.4, -14.0, 180.0)):
            with P.at((x, 0.0, z), yaw=yaw):
                P.cyl((0.0, 0.0, 0.0), 0.03, 2.3, steel, 6, name="sign_post")
                P.cyl((0.0, 1.95, 0.03), 0.38, 0.02, red, 8, axis="z", name="stop_sign")
                P.box(-0.26, 0.26, 1.9, 2.0, 0.05, 0.055, white, "stop_bar")
                P.box(-0.4, 0.4, 1.0, 1.4, 0.03, 0.05, yellow, "sign_board")
                P.box(-0.32, 0.32, 1.12, 1.2, 0.05, 0.055, dark, "sign_text")
                P.box(-0.25, 0.25, 1.24, 1.3, 0.05, 0.055, dark, "sign_text")
                P.hit(-0.05, 0.05, 0.0, 2.3, -0.05, 0.05, "metal")

    # ---- Stores under a tarpaulin behind the booth, and loose things.
    with P.collide("Stores behind the booth"):
        with P.at((-7.8, 0.0, -1.2), yaw=5.0):
            P.pallet(wood)
            for x, z, yaw, size in ((-0.25, -0.15, 0.0, (0.6, 0.4, 0.45)), (0.3, -0.2, 6.0, (0.5, 0.4, 0.5)), (-0.2, 0.25, -4.0, (0.6, 0.3, 0.35))):
                with P.at((x, 0.14, z), yaw=yaw):
                    P.crate(wood, rust, size)
            P.solid([(-0.7, 0.14, 0.55), (0.7, 0.14, 0.55), (0.7, 0.14, -0.5), (-0.7, 0.14, -0.5),
                     (-0.55, 0.7, 0.4), (0.6, 0.72, 0.35), (0.6, 0.68, -0.4), (-0.55, 0.62, -0.42)], canvas, "tarpaulin")
            P.hit(-0.7, 0.7, 0.0, 0.7, -0.5, 0.55)
        for x, z in ((-8.3, 0.6), (-8.9, 0.2)):
            with P.at((x, 0.0, z)):
                P.oil_drum(rust, steel)
                P.hit(-0.29, 0.29, 0.0, 0.88, -0.29, 0.29, "metal")
    P.litter([paper, white], [(2.0, 3.0, 20, 0.3, 0.21, 0), (-2.2, -4.0, 70, 0.21, 0.3, 0), (5.0, -0.6, 35, 0.3, 0.2, 1),
                              (-5.2, 2.6, 110, 0.21, 0.3, 0), (8.2, -3.0, 5, 0.3, 0.21, 0)])
    # A coil of wire hung on the left sandbags.
    with P.at((-6.1, 0.97, -6.2)):
        P.cyl((0.0, 0.0, -0.06), 0.22, 0.12, steel, 10, axis="z", name="wire_coil", caps=False)


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    build_checkpoint()
    P.finish()


if __name__ == "__build__":
    build()
