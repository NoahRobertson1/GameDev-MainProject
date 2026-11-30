"""Builds the roadside shop (data/locations/convenience_store.json) for
export_model.py to export (the "convenience_store" entry in assets.json).

One model holds everything that never moves: a low brick-and-render shop
with a flat roof and an awning, its car park, and what is left inside: the
counter, wall shelves and two rows of shop shelving (one pulled over), tall
coolers along the back of the shop floor, and a storeroom behind with racks,
pallets and cartons; outside, a bench, a bin, a skip and pallets at the
back. Objects named "door_front_*" and "door_back_*" make the two doors,
separate models (origin half-way up the hinge edge, the panel along +X).

Game coordinates (metres, y up): the origin is on the ground under the
middle of the building, and +Z is the front, facing the road.

    building   x -6..6, z -4..4: floor 0.15 m up, walls 0.2 m thick, 3.2 m high
    front      door 1.1 x 2.1 m (x -0.55..0.55); windows x -5.2..-1.6 (boarded)
               and x 1.6..5.2 (smashed, open)
    partition  z = -1.6, doorway x 3.2..4.2; behind it the storeroom, with a
               back door 1.0 x 2.05 m in the back wall (x -4.6..-3.6)
    car park   x -9..9, z 4..11, its top 0.08 m up

What is solid is the invisible boxes in the location file; run with
PLACES_COLLIDERS set to write them out (see places.py). They are all that
bullets, eyes and the hand reaching for something meet, so a shelf's box
stops at the shelf things are left on: anything inside a box is out of reach.
"""

import importlib.util
from pathlib import Path


def _load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


P = _load("places")

FLOOR = 0.15
TOP = 3.2
WALL = 0.2
SLAB = 0.08


def gondola(frame, board, length=3.6, height=1.5, depth=0.8, shelves=3):
    """Double-sided shop shelving along X, standing on the origin."""
    P.box(-length / 2, length / 2, 0.0, 0.12, -depth / 2, depth / 2, frame, "gondola")
    P.box(-length / 2, length / 2, 0.12, height, -0.02, 0.02, frame, "gondola")
    for x in (-length / 2, length / 2 - 0.04):
        P.box(x, x + 0.04, 0.12, height, -depth / 2, depth / 2, frame, "gondola")
    for i in range(1, shelves + 1):
        y = 0.12 + i * (height - 0.3) / shelves
        P.box(-length / 2 + 0.04, length / 2 - 0.04, y, y + 0.025, -depth / 2, depth / 2, board, "gondola")


def wall_shelves(frame, board, length, height=2.0, depth=0.4, shelves=4):
    """Shelving against a wall, its back along z = 0, its front towards +Z, centred on the origin."""
    P.box(-length / 2, length / 2, 0.0, height, 0.0, 0.015, frame, "shelves")
    count = max(2, int(round(length / 1.2)) + 1)
    for i in range(count):
        x = -length / 2 + i * (length - 0.04) / (count - 1)
        P.box(x, x + 0.04, 0.0, height, 0.0, depth, frame, "shelves")
    for i in range(shelves + 1):
        y = 0.1 + i * (height - 0.15) / shelves
        P.box(-length / 2, length / 2, y, y + 0.025, 0.015, depth, board, "shelves")


def cooler(body, dark, glass, steel, door_open=0.0):
    """A tall glass-doored cooler, 1.2 wide, 0.7 deep, 2.0 tall, its back along z = 0."""
    P.box(-0.6, 0.6, 0.0, 2.0, 0.0, 0.05, body, "cooler")
    P.box(-0.6, -0.55, 0.0, 2.0, 0.05, 0.7, body, "cooler")
    P.box(0.55, 0.6, 0.0, 2.0, 0.05, 0.7, body, "cooler")
    P.box(-0.6, 0.6, 0.0, 0.25, 0.05, 0.7, dark, "cooler")
    P.box(-0.6, 0.6, 1.8, 2.0, 0.05, 0.7, body, "cooler")
    for y in (0.7, 1.15, 1.55):
        P.box(-0.55, 0.55, y, y + 0.015, 0.05, 0.62, steel, "cooler_rack")
    # Two doors: steel frames with what glass is left; one may hang open.
    for side, angle in ((-1.0, 0.0), (1.0, door_open)):
        with P.at((side * 0.55, 0.25, 0.7), yaw=angle if side > 0 else 0.0):
            x0, x1 = (0.0, 0.55) if side < 0 else (-0.55, 0.0)
            for a, b in ((x0, x0 + 0.03), (x1 - 0.03, x1)):
                P.box(a, b, 0.0, 1.55, -0.02, 0.0, steel, "cooler_door")
            P.box(x0, x1, 0.0, 0.03, -0.02, 0.0, steel, "cooler_door")
            P.box(x0, x1, 1.52, 1.55, -0.02, 0.0, steel, "cooler_door")
            if side < 0:
                P.box(x0 + 0.03, x1 - 0.03, 0.03, 1.52, -0.012, -0.008, glass, "cooler_glass")


def stock(colours, spots):
    """What is left on the shelves: (x, y, z, kind, colour)."""
    for x, y, z, kind, which in spots:
        mat = colours[which % len(colours)]
        with P.at((x, y, z)):
            if kind == "tin":
                P.cyl((0.0, 0.0, 0.0), 0.045, 0.11, mat, 8, name="stock")
            elif kind == "bottle":
                P.bottle(mat, colours[0], 0.27, 0.04)
            elif kind == "jar":
                P.cyl((0.0, 0.0, 0.0), 0.05, 0.14, mat, 8, name="stock")
                P.cyl((0.0, 0.14, 0.0), 0.045, 0.015, colours[0], 8, name="stock")
            elif kind == "packet":
                P.box(-0.08, 0.08, 0.0, 0.2, -0.035, 0.035, mat, "stock")
            else:
                P.box(-0.14, 0.14, 0.0, 0.14, -0.1, 0.1, mat, "stock")


def build_shop():
    asphalt = P.tex("st_asphalt", "Asphalt012", 4.0, tint=(0.82, 0.82, 0.82))
    brick = P.tex("st_brick", "Bricks106A", 2.0, tint=(0.8, 0.72, 0.66), size=512)
    plaster = P.tex("st_plaster", "PaintedPlaster017", 2.5, tint=(0.8, 0.78, 0.68))
    concrete = P.tex("st_concrete", "Concrete034", 2.5, size=512)
    floor_mat = P.tex("st_floor", "Concrete034", 1.2, tint=(0.7, 0.66, 0.58), size=512)
    roofing = P.tex("st_roof", "CorrugatedSteel006A", 2.0, tint=(0.55, 0.53, 0.5), size=512)
    wood = P.tex("st_wood", "Planks037A", 1.5, size=512)
    rust = P.tex("st_rust", "Rust004", 1.5, size=512)
    white = P.flat("st_white", (0.76, 0.75, 0.7))
    cream = P.flat("st_cream", (0.7, 0.66, 0.54))
    dark = P.flat("st_dark", (0.07, 0.07, 0.07), 0.5)
    steel = P.flat("st_steel", (0.36, 0.37, 0.38), 0.45)
    blue = P.flat("st_blue", (0.13, 0.24, 0.42))
    red = P.flat("st_red", (0.5, 0.12, 0.1))
    green = P.flat("st_green", (0.18, 0.32, 0.18))
    yellow = P.flat("st_yellow", (0.66, 0.55, 0.14))
    orange = P.flat("st_orange", (0.62, 0.32, 0.1))
    glass = P.flat("st_glass", (0.2, 0.25, 0.25), 0.15)
    card = P.flat("st_card", (0.5, 0.39, 0.26), 0.9)
    paper = P.flat("st_paper", (0.72, 0.7, 0.62), 0.9)
    colours = [dark, red, blue, yellow, green, white, orange]

    # ---- The car park in front, and a kerb along the shop front.
    with P.collide("The car park, the base and the floor"):
        P.box(-9.0, 9.0, -0.5, SLAB, 4.0, 11.0, asphalt, "carpark")
        P.hit(-9.0, 9.0, -0.5, SLAB, 4.0, 11.0, "rock")
        for x in (-6.0, -3.0, 3.0, 6.0):
            P.box(x - 0.05, x + 0.05, SLAB + 0.002, SLAB + 0.005, 6.0, 10.6, white, "line")
        for x, z, sx, sz in ((-4.4, 8.0, 1.3, 1.0), (4.6, 7.2, 1.0, 1.6), (0.6, 9.4, 0.8, 0.8)):
            P.box(x - sx / 2, x + sx / 2, SLAB + 0.002, SLAB + 0.004, z - sz / 2, z + sz / 2, dark, "stain")
        P.box(-6.3, 6.3, -0.4, FLOOR, -4.3, 5.2, concrete, "base")
        P.hit(-6.3, 6.3, 0.0, FLOOR, -4.3, 5.2, "rock")
        P.box(-5.8, 5.8, FLOOR, FLOOR + 0.004, -3.8, 3.8, floor_mat, "floor")

    # ---- Walls: brick to the sills, render above (the render is a skin over the bricks' upper part).
    with P.collide("Walls: the front (door and the smashed window left open), sides, back (door left open), partition"):
        front = [(0.8, 4.4, FLOOR + 0.8, FLOOR + 2.4), (5.45, 6.55, FLOOR, FLOOR + 2.1), (7.6, 11.2, FLOOR + 0.8, FLOOR + 2.4)]
        P.wall(-6.0, 3.9, 6.0, 3.9, FLOOR, TOP, WALL, plaster, front, material="rock")
        P.wall(-6.0, -3.9, 6.0, -3.9, FLOOR, TOP, WALL, plaster, [(1.4, 2.4, FLOOR, FLOOR + 2.05)], material="rock")
        P.wall(-5.9, -3.8, -5.9, 3.8, FLOOR, TOP, WALL, plaster, material="rock")
        P.wall(5.9, -3.8, 5.9, 3.8, FLOOR, TOP, WALL, plaster, [(2.8, 4.0, FLOOR + 1.3, FLOOR + 2.2)], material="rock")
        P.wall(-5.8, -1.6, 5.8, -1.6, FLOOR, TOP - 0.15, 0.12, plaster, [(9.0, 10.0, FLOOR, FLOOR + 2.05)], material="rock")
    # A brick skirt round the outside, to sill height.
    P.box(-6.04, -0.55, FLOOR, FLOOR + 0.8, 4.0, 4.04, brick, "skirt")
    P.box(0.55, 6.04, FLOOR, FLOOR + 0.8, 4.0, 4.04, brick, "skirt")
    P.box(-6.04, -6.0, FLOOR, FLOOR + 0.8, -4.04, 4.04, brick, "skirt")
    P.box(6.0, 6.04, FLOOR, FLOOR + 0.8, -4.04, 4.04, brick, "skirt")
    P.box(-6.04, -4.6, FLOOR, FLOOR + 0.8, -4.04, -4.0, brick, "skirt")
    P.box(-3.6, 6.04, FLOOR, FLOOR + 0.8, -4.04, -4.0, brick, "skirt")

    # ---- Ceiling, flat roof with a parapet, the sign over the front, the awning.
    P.box(-6.0, 6.0, TOP - 0.15, TOP, -4.0, 4.0, plaster, "ceiling")
    P.box(-6.2, 6.2, TOP, TOP + 0.1, -4.2, 4.2, roofing, "roof")
    for x0, x1, z0, z1 in ((-6.2, 6.2, 4.05, 4.2), (-6.2, 6.2, -4.2, -4.05), (-6.2, -6.05, -4.2, 4.2), (6.05, 6.2, -4.2, 4.2)):
        P.box(x0, x1, TOP + 0.1, TOP + 0.45, z0, z1, plaster, "parapet")
    P.box(-4.0, 4.0, TOP - 0.5, TOP + 0.4, 4.2, 4.26, blue, "sign")
    P.box(-3.7, 3.7, TOP - 0.32, TOP + 0.22, 4.26, 4.265, white, "sign_face")
    for i in range(8):
        x = -3.2 + i * 0.85
        P.box(x, x + 0.5, TOP - 0.2, TOP + 0.1, 4.265, 4.27, blue, "sign_letter")
    with P.collide("The awning's posts"):
        for x in (-5.6, 5.6):
            P.box(x - 0.05, x + 0.05, FLOOR, 2.75, 5.0, 5.1, rust, "awning_post", "metal")
    P.solid([(-5.9, 2.72, 5.2), (5.9, 2.72, 5.2), (5.9, 2.95, 4.0), (-5.9, 2.95, 4.0),
             (-5.9, 2.76, 5.2), (5.9, 2.76, 5.2), (5.9, 2.99, 4.0), (-5.9, 2.99, 4.0)], roofing, "awning")

    # ---- The front: plywood over the left window, glass teeth in the right one, door frame.
    with P.collide("Plywood over the left window"):
        for i, (x, tilt) in enumerate(((-4.3, 1.5), (-2.5, -2.0))):
            with P.at((x, FLOOR + 1.6, 4.0), roll=tilt):
                P.box(-0.95, 0.95, -0.85, 0.85, 0.0, 0.02, wood, "plywood")
        P.hit(-5.2, -1.6, FLOOR + 0.8, FLOOR + 2.4, 3.8, 4.02)
    for x in (1.6, 3.4, 5.16):
        P.box(x, x + 0.04, FLOOR + 0.8, FLOOR + 2.4, 3.88, 3.92, steel, "frame")
    P.box(1.6, 5.2, FLOOR + 0.76, FLOOR + 0.8, 3.76, 4.06, cream, "sill")
    P.prism([(1.64, FLOOR + 0.8), (2.5, FLOOR + 0.8), (1.64, FLOOR + 1.6)], 3.895, 3.905, glass, "shard")
    P.prism([(4.5, FLOOR + 2.4), (5.16, FLOOR + 2.4), (5.16, FLOOR + 1.3)], 3.895, 3.905, glass, "shard")
    P.prism([(3.44, FLOOR + 0.8), (3.9, FLOOR + 0.8), (3.44, FLOOR + 1.2)], 3.895, 3.905, glass, "shard")
    for x0, x1 in ((-0.67, -0.55), (0.55, 0.67)):
        P.box(x0, x1, FLOOR, FLOOR + 2.16, 3.78, 4.02, cream, "doorframe")
    P.box(-0.67, 0.67, FLOOR + 2.1, FLOOR + 2.16, 3.78, 4.02, cream, "doorframe")

    # ---- The shop floor.
    with P.collide("Shop floor: counter, wall shelves, shelving rows, coolers"):
        # The counter, to the right of the door, with a cigarette rack on the wall behind it.
        with P.at((4.0, FLOOR, 2.0)):
            P.box(-1.4, 0.6, 0.0, 0.95, -0.3, 0.3, wood, "counter", True)
            P.box(-1.45, 0.65, 0.95, 1.0, -0.35, 0.35, cream, "counter_top")
            P.box(-1.4, -1.1, 0.0, 0.95, 0.3, 1.3, wood, "counter", True)
            P.box(-1.45, -1.05, 0.95, 1.0, 0.3, 1.35, cream, "counter_top")
            P.box(-0.5, 0.5, 1.0, 1.25, -0.3, -0.26, glass, "counter_screen")
        with P.at((5.78, FLOOR, 1.2), yaw=90.0):
            wall_shelves(steel, cream, 2.0, 2.0, 0.25, 5)
        stock(colours, [(5.62, FLOOR + 1.24, 0.6, "packet", 1), (5.62, FLOOR + 1.24, 0.8, "packet", 2), (5.62, FLOOR + 1.61, 1.5, "packet", 5),
                        (5.62, FLOOR + 0.87, 1.9, "packet", 3), (5.62, FLOOR + 0.5, 0.9, "carton", 6)])
        # Shelving along the left wall.
        with P.at((-5.78, FLOOR, 1.0), yaw=-90.0):
            wall_shelves(steel, cream, 4.4, 2.0, 0.4, 4)
            P.hit(-2.2, 2.2, 0.0, 1.05, 0.0, 0.4, "metal")  # To the third shelf: what lies on it can be reached
        stock(colours, [(-5.55, FLOOR + 0.125, -0.6, "carton", 4), (-5.55, FLOOR + 0.125, 0.1, "carton", 4), (-5.6, FLOOR + 0.59, 0.8, "jar", 1),
                        (-5.6, FLOOR + 0.59, 0.95, "jar", 1), (-5.6, FLOOR + 0.59, 2.4, "tin", 2), (-5.6, FLOOR + 1.05, -0.2, "bottle", 4),
                        (-5.6, FLOOR + 1.05, 1.6, "packet", 3), (-5.6, FLOOR + 1.51, 2.8, "tin", 6), (-5.6, FLOOR + 1.51, 0.4, "jar", 3)])
        # Two rows down the shop: one standing, one pulled over against it.
        with P.at((-3.5, FLOOR, 1.0), yaw=90.0):
            gondola(steel, cream)
            P.hit(-1.8, 1.8, 0.0, 0.945, -0.4, 0.4, "metal")  # To its second shelf, likewise
        stock(colours, [(-3.72, FLOOR + 0.545, 0.2, "tin", 1), (-3.72, FLOOR + 0.545, 0.35, "tin", 1), (-3.3, FLOOR + 0.945, 1.8, "packet", 5),
                        (-3.72, FLOOR + 0.945, -0.4, "jar", 4), (-3.3, FLOOR + 0.145, 0.9, "carton", 6), (-3.3, FLOOR + 0.545, 2.4, "bottle", 2)])
        with P.at((-1.75, FLOOR, 0.7), yaw=84.0, pitch=62.0):
            gondola(steel, cream, 3.2)
        with P.at((-2.3, FLOOR, 0.7), yaw=84.0):
            P.hit(-1.6, 1.6, 0.0, 0.9, -0.75, 0.75, "metal")
        stock(colours, [(-0.9, FLOOR, 1.6, "tin", 2), (-0.5, FLOOR, 0.4, "jar", 1), (-1.1, FLOOR, -0.6, "carton", 4), (0.3, FLOOR, 2.6, "tin", 6)])
        for x, z, yaw, which in ((-0.2, 1.2, 20.0, 3), (0.9, 0.1, 110.0, 1), (-0.8, 2.5, 60.0, 2)):
            with P.at((x, FLOOR + 0.045, z), yaw=yaw, roll=90.0):
                P.cyl((0.0, 0.0, 0.0), 0.045, 0.11, colours[which], 8, name="stock")
        # Coolers along the back of the shop floor, one door hanging open.
        for i, x in enumerate((-0.2, 1.0, 2.2)):
            with P.at((x, FLOOR, -1.52)):
                cooler(white, dark, glass, steel, door_open=-75.0 if i == 1 else 0.0)
                P.hit(-0.6, 0.6, 0.0, 0.715, 0.0, 0.7, "metal")  # To the lowest rack, likewise
        stock(colours, [(-0.4, FLOOR + 0.715, -1.2, "bottle", 4), (0.1, FLOOR + 1.165, -1.2, "bottle", 2), (2.0, FLOOR + 0.715, -1.2, "bottle", 4),
                        (2.5, FLOOR + 0.715, -1.25, "bottle", 6)])
        # A stand of newspapers by the door, and a floor mat.
        with P.at((-1.1, FLOOR, 3.4)):
            P.box(-0.3, 0.3, 0.0, 0.9, -0.2, 0.2, steel, "rack", "metal")
            P.box(-0.28, 0.28, 0.5, 0.86, 0.2, 0.22, paper, "rack_papers")
        P.box(-0.5, 0.5, FLOOR + 0.004, FLOOR + 0.012, 3.0, 3.6, dark, "mat")
    P.box(5.78, 5.795, FLOOR + 1.6, FLOOR + 2.2, -1.2, -0.4, paper, "poster")
    P.box(-5.795, -5.78, FLOOR + 2.2, FLOOR + 2.6, -1.3, 3.2, red, "banner")

    # ---- The storeroom behind: racks, pallets with cartons, a mop bucket, a desk.
    with P.collide("Storeroom: racks, pallets, the desk"):
        with P.at((1.0, FLOOR, -3.78)):
            wall_shelves(rust, wood, 3.6, 2.2, 0.5, 3)
            P.hit(-1.8, 1.8, 0.0, 2.2, 0.0, 0.5, "metal")
        for x, y, z, yaw, size in ((0.0, FLOOR + 0.125, -3.5, 5.0, (0.5, 0.35, 0.4)), (0.7, FLOOR + 0.125, -3.5, -8.0, (0.45, 0.3, 0.38)),
                                   (2.2, FLOOR + 0.125, -3.52, 3.0, (0.5, 0.35, 0.4)), (1.4, FLOOR + 0.83, -3.5, 12.0, (0.5, 0.35, 0.4)),
                                   (0.2, FLOOR + 1.53, -3.5, -4.0, (0.4, 0.3, 0.35)), (2.4, FLOOR + 0.83, -3.5, 0.0, (0.45, 0.3, 0.38))):
            with P.at((x, y, z), yaw=yaw):
                P.cardboard_box(card, paper, size)
        with P.at((-1.6, FLOOR, -3.25), yaw=4.0):
            P.pallet(wood)
            P.hit(-0.6, 0.6, 0.0, 0.14, -0.5, 0.5)
            for x, z, yaw in ((-0.3, -0.2, 0.0), (0.25, -0.22, 4.0), (-0.28, 0.24, -3.0)):
                with P.at((x, 0.14, z), yaw=yaw):
                    P.cardboard_box(card, paper)
            P.hit(-0.58, 0.55, 0.14, 0.5, -0.45, 0.45)
        with P.at((5.3, FLOOR, -2.7), yaw=90.0):
            P.box(-0.7, 0.7, 0.72, 0.76, -0.35, 0.35, wood, "desk")
            P.box(-0.7, -0.66, 0.0, 0.72, -0.33, 0.33, wood, "desk")
            P.box(0.66, 0.7, 0.0, 0.72, -0.33, 0.33, wood, "desk")
            P.box(-0.7, 0.7, 0.3, 0.72, 0.31, 0.33, wood, "desk")
            P.hit(-0.7, 0.7, 0.0, 0.76, -0.35, 0.35)
            P.box(-0.3, 0.0, 0.76, 0.79, -0.2, 0.05, paper, "ledger")
        with P.at((-5.2, FLOOR, -2.2)):
            P.cyl((0.0, 0.0, 0.0), 0.16, 0.28, yellow, 10, top_radius=0.19, name="bucket")
            with P.at((0.05, 0.0, 0.0), roll=-14.0):
                P.cyl((0.0, 0.0, 0.0), 0.015, 1.4, wood, 6, name="mop")
    with P.at((0.0, FLOOR, 0.0)):
        P.litter([paper, card, white], [(0.6, 3.0, 30, 0.3, 0.21, 0), (2.0, 0.8, 75, 0.21, 0.3, 0), (-2.6, 2.9, 10, 0.4, 0.3, 1),
                                         (-4.6, -0.9, 50, 0.3, 0.21, 0), (3.6, -2.6, 20, 0.3, 0.21, 0), (-3.0, -3.0, 80, 0.5, 0.35, 1),
                                         (1.2, 1.9, 140, 0.25, 0.2, 2), (4.9, 3.2, 15, 0.21, 0.3, 0)])

    # ---- Outside: a bench and a bin at the front, a skip, pallets and crates at the back.
    with P.collide("Outside: bench, bin, the skip and what is stacked at the back"):
        with P.at((-3.6, FLOOR, 4.55)):
            P.box(-0.9, 0.9, 0.4, 0.45, -0.2, 0.2, wood, "bench")
            P.box(-0.9, 0.9, 0.55, 0.85, -0.22, -0.18, wood, "bench")
            for x in (-0.8, 0.74):
                P.box(x, x + 0.06, 0.0, 0.85, -0.22, -0.16, rust, "bench")
                P.box(x, x + 0.06, 0.0, 0.4, 0.12, 0.18, rust, "bench")
            P.hit(-0.9, 0.9, 0.0, 0.45, -0.22, 0.2)
        with P.at((2.4, FLOOR, 4.6)):
            P.cyl((0.0, 0.0, 0.0), 0.2, 0.75, green, 10, top_radius=0.24, name="bin")
            P.hit(-0.22, 0.22, 0.0, 0.75, -0.22, 0.22, "metal")
        with P.at((2.6, 0.0, -6.0), yaw=8.0):
            P.box(-1.1, 1.1, 0.12, 1.25, -0.7, 0.7, P.tex("st_skip", "Rust004", 1.5, tint=(0.5, 0.62, 0.5), size=512), "skip", "metal")
            P.box(-1.14, 1.14, 1.25, 1.3, -0.74, 0.1, dark, "skip_lid")
            for x in (-0.9, 0.9):
                for z in (-0.55, 0.55):
                    P.cyl((x, 0.0, z), 0.07, 0.12, dark, 6, name="skip_wheel")
        with P.at((-1.2, 0.0, -5.4), yaw=-12.0):
            P.pallet(wood)
            with P.at((0.0, 0.14, 0.0), yaw=6.0):
                P.pallet(wood)
            with P.at((0.0, 0.28, 0.0), yaw=-5.0):
                P.pallet(wood)
            P.hit(-0.6, 0.6, 0.0, 0.42, -0.5, 0.5)
        with P.at((-5.0, 0.0, -5.0), yaw=20.0):
            P.crate(wood, rust, (0.9, 0.6, 0.6))
            P.hit(-0.45, 0.45, 0.0, 0.6, -0.3, 0.3)
            with P.at((0.1, 0.6, 0.0), yaw=25.0):
                P.crate(wood, rust, (0.6, 0.4, 0.45))
        for x, z, yaw in ((0.8, -5.0, 40.0), (0.2, -6.2, -20.0), (4.6, -5.1, 75.0)):
            with P.at((x, 0.0, z), yaw=yaw):
                P.cardboard_box(card, paper, (0.5, 0.3, 0.4))
    with P.at((0.0, SLAB, 0.0)):
        P.litter([paper, card, white], [(-5.0, 7.0, 20, 0.3, 0.21, 0), (1.5, 6.2, 70, 0.4, 0.3, 1), (6.5, 9.0, 35, 0.3, 0.2, 2),
                                         (-1.0, 9.8, 100, 0.21, 0.3, 0), (3.8, 5.6, 5, 0.5, 0.35, 1)])


def build_doors():
    steel = P.flat("st_door_steel", (0.32, 0.34, 0.35), 0.45)
    paint = P.flat("st_door_paint", (0.16, 0.24, 0.36), 0.55)
    board = P.flat("st_door_board", (0.44, 0.35, 0.25), 0.8)
    dark = P.flat("st_door_dark", (0.08, 0.08, 0.08), 0.4)
    # The shop door, 1.1 x 2.1 m: a painted frame, its glass boarded from inside.
    with P.part("door_front_"):
        P.box(0.0, 1.1, -1.05, 1.05, -0.025, 0.025, paint, "panel")
        P.box(0.1, 1.0, -0.1, 0.95, -0.03, 0.03, board, "boards")
        P.box(0.1, 1.0, -0.95, -0.25, -0.03, 0.03, steel, "kick")
        P.box(0.94, 0.98, -0.2, 0.2, 0.03, 0.09, dark, "handle")
        P.box(0.94, 0.98, -0.2, 0.2, -0.09, -0.03, dark, "handle")
    # The storeroom's back door, 1.0 x 2.05 m: plain steel, dented.
    with P.part("door_back_"):
        P.box(0.0, 1.0, -1.025, 1.025, -0.02, 0.02, steel, "panel")
        P.box(0.06, 0.94, -0.95, 0.95, -0.026, 0.026, paint, "skin")
        P.box(0.86, 0.9, -0.1, 0.06, 0.026, 0.08, dark, "handle")
        P.box(0.86, 0.9, -0.1, 0.06, -0.08, -0.026, dark, "handle")


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    build_shop()
    build_doors()
    P.finish()


if __name__ == "__build__":
    build()
