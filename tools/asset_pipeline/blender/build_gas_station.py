"""Builds the abandoned petrol station (data/locations/gas_station.json) for
export_model.py to export (the "gas_station" entry in assets.json).

One model holds everything that never moves: the asphalt forecourt, the
pump island with its two pumps under a steel canopy, the price sign by the
road, and the kiosk at the back (a shop room with a counter, shelves and a display stand pulled over, and
a small office behind a partition) with what was left in and round it:
drums, cartons, a broken pallet, litter. Objects named "door_*" make the
kiosk's door, a separate model (origin half-way up its hinge edge, the panel
along +X).

Game coordinates (metres, y up): the origin is on the ground in the middle
of the forecourt's front half, and +Z faces the road.

    forecourt  x -11..11, z -10..9, its top 0.08 m up
    island     x -3.6..3.6, z 3.4..4.6, 0.2 m high; pumps at x = -1.9 and 1.9
    canopy     x -6.5..6.5, z 0.5..7.5, underside 4.4 m up, on two columns
    kiosk      x -5..3, z -9..-4: floor 0.15 m up, walls 0.2 m thick and
               3.05 m high; door 1.0 x 2.1 m in the front wall (x -0.5..0.5),
               shop window x -4.3..-1.3; the office is x 0.8..2.8, through a
               doorway in the partition (z -5.8..-4.8)

What is solid is the invisible boxes in the location file; run with
PLACES_COLLIDERS set to write them out (see places.py). They are all that
bullets, eyes and the hand reaching for something meet, so a shelf's box
stops at the shelf things are left on: anything inside a box is out of reach.

Runs inside Blender with TEXTURES set to the AmbientCG downloads.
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
TOP = 3.05
WALL = 0.2
SLAB = 0.08


def pump(body, dark, white, red, glass):
    """An old petrol pump on the origin, its face towards +Z and -Z: 0.9 wide, 0.5 deep, 1.75 tall."""
    P.box(-0.45, 0.45, 0.0, 0.12, -0.25, 0.25, dark, "pump")                # Plinth
    P.box(-0.42, 0.42, 0.12, 1.05, -0.22, 0.22, body, "pump")               # Cabinet
    P.box(-0.45, 0.45, 1.05, 1.6, -0.25, 0.25, white, "pump")               # Head with the dials
    P.box(-0.47, 0.47, 1.6, 1.75, -0.27, 0.27, red, "pump")                 # Cap
    for z, sign in ((0.251, 1.0), (-0.251, -1.0)):
        P.box(-0.34, 0.34, 1.14, 1.5, min(z, z + 0.004 * sign), max(z, z + 0.004 * sign), glass, "pump_dial")
        for row, y in enumerate((1.4, 1.28, 1.17)):
            P.box(-0.28, 0.1, y, y + 0.08, min(z + 0.004 * sign, z + 0.008 * sign), max(z + 0.004 * sign, z + 0.008 * sign), white, "pump_dial")
        P.box(-0.3, 0.3, 0.3, 0.9, min(z - 0.03 * sign, z - 0.026 * sign), max(z - 0.03 * sign, z - 0.026 * sign), dark, "pump_panel")
    # The nozzle in its holster on the right side, and the hose looping down from the head.
    P.box(0.42, 0.5, 0.85, 1.0, -0.06, 0.06, dark, "pump_holster")
    P.cyl((0.5, 0.98, 0.0), 0.022, 0.26, dark, 6, axis="y", name="pump_nozzle")
    P.cyl((0.5, 1.2, 0.0), 0.018, 0.18, dark, 6, axis="x", name="pump_nozzle")
    for (x0, y0), (x1, y1) in (((0.47, 1.5), (0.62, 1.2)), ((0.62, 1.2), (0.66, 0.6)), ((0.66, 0.6), (0.6, 0.35)), ((0.6, 0.35), (0.52, 0.86))):
        length = ((x1 - x0) ** 2 + (y1 - y0) ** 2) ** 0.5
        import math
        with P.at((x0, y0, 0.12), roll=math.degrees(math.atan2(y1 - y0, x1 - x0)) - 90.0):
            P.cyl((0.0, 0.0, 0.0), 0.016, length, dark, 6, name="pump_hose")
    P.hit(-0.47, 0.47, 0.0, 1.75, -0.27, 0.27, "metal")


def shelf_unit(frame, board, width=1.8, height=1.9, depth=0.4, shelves=4):
    """Steel shop shelving against a wall, its back along z = 0 and its front towards +Z."""
    for x in (-width / 2, width / 2 - 0.04):
        P.box(x, x + 0.04, 0.0, height, 0.0, depth, frame, "shelf")
    P.box(-width / 2, width / 2, 0.0, height, 0.0, 0.015, frame, "shelf")
    for i in range(shelves + 1):
        y = 0.08 + i * (height - 0.12) / shelves
        P.box(-width / 2 + 0.04, width / 2 - 0.04, y, y + 0.03, 0.015, depth, board, "shelf")


def goods(colours, spots):
    """Tins, bottles and cartons left on shelves: (x, y, z, kind, which colour)."""
    for x, y, z, kind, which in spots:
        mat = colours[which % len(colours)]
        with P.at((x, y, z)):
            if kind == "tin":
                P.cyl((0.0, 0.0, 0.0), 0.05, 0.12, mat, 8, name="goods")
            elif kind == "can":
                P.box(-0.07, 0.07, 0.0, 0.22, -0.045, 0.045, mat, "goods")
                P.cyl((0.03, 0.22, 0.0), 0.018, 0.03, colours[0], 6, name="goods")
            elif kind == "bottle":
                P.bottle(mat, colours[0], 0.26, 0.04)
            else:
                P.box(-0.11, 0.11, 0.0, 0.16, -0.08, 0.08, mat, "goods")


def build_station():
    asphalt = P.tex("gs_asphalt", "Asphalt012", 4.0, tint=(0.8, 0.8, 0.8))
    concrete = P.tex("gs_concrete", "Concrete034", 2.5, size=512)
    plaster = P.tex("gs_plaster", "PaintedPlaster017", 2.5, tint=(0.82, 0.8, 0.72))
    rust = P.tex("gs_rust", "Rust004", 1.5, size=512)
    roofing = P.tex("gs_roof", "CorrugatedSteel006A", 2.0, tint=(0.6, 0.58, 0.55), size=512)
    wood = P.tex("gs_wood", "Planks037A", 1.5, size=512)
    white = P.flat("gs_white", (0.78, 0.76, 0.7))
    red = P.flat("gs_red", (0.5, 0.13, 0.1))
    dark = P.flat("gs_dark", (0.07, 0.07, 0.07), 0.5)
    steel = P.flat("gs_steel", (0.33, 0.34, 0.35), 0.45)
    yellow = P.flat("gs_yellow", (0.62, 0.5, 0.12))
    blue = P.flat("gs_blue", (0.16, 0.25, 0.38))
    green = P.flat("gs_green", (0.2, 0.3, 0.18))
    glass = P.flat("gs_glass", (0.2, 0.24, 0.24), 0.15)
    card = P.flat("gs_card", (0.48, 0.38, 0.26), 0.9)
    paper = P.flat("gs_paper", (0.7, 0.68, 0.6), 0.9)
    floor_mat = P.tex("gs_floor", "Concrete034", 2.0, tint=(0.62, 0.6, 0.56), size=512)

    # ---- The forecourt, and the oil it has soaked up.
    with P.collide("The forecourt, the island and its kerb"):
        P.box(-11.0, 11.0, -0.5, SLAB, -10.0, 9.0, asphalt, "forecourt")
        P.hit(-11.0, 11.0, -0.5, SLAB, -10.0, 9.0, "rock")
        for x, z, sx, sz in ((-1.6, 2.6, 1.6, 1.0), (2.4, 5.6, 1.2, 1.5), (-4.0, 6.0, 0.9, 0.7), (6.0, -1.0, 1.4, 1.1), (-7.5, 2.0, 0.8, 1.3)):
            P.box(x - sx / 2, x + sx / 2, SLAB + 0.002, SLAB + 0.004, z - sz / 2, z + sz / 2, dark, "stain")
        # Faded bay lines.
        for x in (-5.6, 5.6):
            P.box(x - 0.06, x + 0.06, SLAB + 0.002, SLAB + 0.005, 1.0, 7.0, white, "line")
        # The island: a concrete kerb with the pumps and the canopy's columns on it.
        P.box(-3.6, 3.6, SLAB, 0.2, 3.4, 4.6, concrete, "island")
        P.hit(-3.6, 3.6, 0.0, 0.2, 3.4, 4.6, "rock")
        # Lids of the buried tanks.
        for x, z in ((-8.0, 6.5), (-8.0, 5.3), (-9.2, 5.9)):
            P.cyl((x, SLAB, z), 0.32, 0.012, steel, 10, name="tank_lid")

    with P.collide("The pumps"):
        for x in (-1.9, 1.9):
            with P.at((x, 0.2, 4.0)):
                pump(rust if x < 0 else P.tex("gs_pump_paint", "Rust004", 1.5, tint=(0.75, 0.6, 0.5), size=512), dark, white, red, glass)
    with P.collide("The canopy's columns, and the bollards guarding the island"):
        for x in (-3.2, 3.2):
            P.box(x - 0.14, x + 0.14, 0.2, 4.4, 3.86, 4.14, rust, "column", "metal")
            P.box(x - 0.3, x + 0.3, 4.2, 4.4, 3.7, 4.3, rust, "column")
        for x in (-3.9, 3.9):
            for z in (3.6, 4.4):
                P.cyl((x, SLAB, z), 0.09, 0.85, yellow, 8, name="bollard")
            P.hit(x - 0.1, x + 0.1, 0.0, 0.95, 3.5, 4.5, "metal")

    # ---- The canopy: a steel deck with a faded fascia, lamp boxes under it.
    P.box(-6.5, 6.5, 4.4, 4.5, 0.5, 7.5, roofing, "canopy")
    P.box(-6.5, 6.5, 4.5, 5.0, 7.38, 7.5, white, "fascia")
    P.box(-6.5, 6.5, 4.5, 5.0, 0.5, 0.62, white, "fascia")
    P.box(-6.5, -6.38, 4.5, 5.0, 0.5, 7.5, white, "fascia")
    P.box(6.38, 6.5, 4.5, 5.0, 0.5, 7.5, white, "fascia")
    P.box(-6.52, 6.52, 4.62, 4.8, 7.5, 7.52, red, "fascia_stripe")
    P.box(-6.52, -6.5, 4.62, 4.8, 0.5, 7.5, red, "fascia_stripe")
    P.box(6.5, 6.52, 4.62, 4.8, 0.5, 7.5, red, "fascia_stripe")
    for z in (2.2, 4.0, 5.8):
        P.box(-6.3, 6.3, 4.28, 4.4, z - 0.07, z + 0.07, rust, "canopy_beam")
    for x in (-4.0, 0.0, 4.0):
        for z in (2.4, 5.6):
            P.box(x - 0.6, x + 0.6, 4.32, 4.4, z - 0.15, z + 0.15, white, "lamp")
    # One fascia panel hangs loose at the front corner.
    with P.at((5.2, 4.5, 7.56), roll=-22.0):
        P.box(-0.9, 0.9, -0.5, 0.0, 0.0, 0.03, white, "fascia_loose")

    # ---- The price sign by the road.
    with P.collide("The price sign's posts"):
        with P.at((8.8, 0.0, 7.6), yaw=20.0):
            for x in (-0.85, 0.85):
                P.box(x - 0.08, x + 0.08, 0.0, 5.2, -0.08, 0.08, rust, "sign_post", "metal")
            P.box(-1.0, 1.0, 2.5, 5.0, -0.06, 0.06, white, "sign_board")
            for z in (0.061, -0.064):
                P.box(-0.9, 0.9, 4.2, 4.9, z, z + 0.003, red, "sign_logo")
                for row in range(3):
                    y = 3.55 - row * 0.5
                    P.box(-0.9, -0.2, y, y + 0.36, z, z + 0.003, blue if row else green, "sign_grade")
                    for digit in range(3):
                        x = 0.05 + digit * 0.29
                        P.box(x, x + 0.22, y + 0.04, y + 0.32, z, z + 0.003, dark, "sign_digit")

    # ---- The kiosk.
    with P.collide("The kiosk: floor, walls (the door and the windows left open), partition"):
        P.box(-5.0, 3.0, -0.4, FLOOR, -9.0, -4.0, concrete, "kiosk_base")
        P.hit(-5.0, 3.0, 0.0, FLOOR, -9.0, -4.0, "rock")
        P.box(-4.8, 2.8, FLOOR, FLOOR + 0.004, -8.8, -4.2, floor_mat, "kiosk_floor")
        P.box(-0.7, 0.7, 0.0, FLOOR * 0.5, -4.0, -3.7, concrete, "kiosk_step")
        # Front: the shop window, the door, the office window (boarded).
        P.wall(-5.0, -4.1, 3.0, -4.1, FLOOR, TOP, WALL, plaster,
               [(0.7, 3.7, FLOOR + 0.9, FLOOR + 2.2), (4.5, 5.5, FLOOR, FLOOR + 2.1), (6.4, 7.5, FLOOR + 1.05, FLOOR + 2.0)], material="rock")
        P.wall(-5.0, -8.9, 3.0, -8.9, FLOOR, TOP, WALL, plaster, [(2.0, 3.0, FLOOR + 1.6, FLOOR + 2.2)], material="rock")
        P.wall(-4.9, -8.8, -4.9, -4.2, FLOOR, TOP, WALL, plaster, material="rock")
        P.wall(2.9, -8.8, 2.9, -4.2, FLOOR, TOP, WALL, plaster, [(1.6, 2.6, FLOOR + 1.05, FLOOR + 2.0)], material="rock")
        P.wall(0.7, -8.8, 0.7, -4.2, FLOOR, TOP - 0.15, 0.12, plaster, [(3.0, 4.0, FLOOR, FLOOR + 2.05)], material="rock")
    # Ceiling and the flat roof with its parapet, and the sign band over the front.
    P.box(-5.0, 3.0, TOP - 0.15, TOP, -9.0, -4.0, plaster, "ceiling")
    P.box(-5.3, 3.3, TOP, TOP + 0.12, -9.3, -3.4, roofing, "roof")
    P.box(-5.3, 3.3, TOP + 0.12, TOP + 0.6, -3.55, -3.4, red, "sign_band")
    P.box(-5.3, 3.3, TOP + 0.22, TOP + 0.5, -3.4, -3.39, white, "sign_band_white")
    for x in (-5.15, 3.15):
        P.box(x - 0.06, x + 0.06, 0.0, TOP, -3.56, -3.44, rust, "awning_post")
    # Window frames, the boards over the office windows, shards of the shop window.
    P.box(-4.3, -1.3, FLOOR + 0.86, FLOOR + 0.9, -4.24, -3.96, wood, "sill")
    for x in (-4.3, -2.8, -1.34):
        P.box(x, x + 0.04, FLOOR + 0.9, FLOOR + 2.2, -4.12, -4.08, steel, "frame")
    P.prism([(-4.26, FLOOR + 0.9), (-3.6, FLOOR + 0.9), (-4.26, FLOOR + 1.5)], -4.105, -4.095, glass, "shard")
    P.prism([(-1.9, FLOOR + 2.2), (-1.34, FLOOR + 2.2), (-1.34, FLOOR + 1.5)], -4.105, -4.095, glass, "shard")
    with P.collide("Boards over the office windows"):
        for i, (y, tilt) in enumerate(((FLOOR + 1.25, 4.0), (FLOOR + 1.55, -6.0), (FLOOR + 1.85, 3.0))):
            with P.at((1.95, y, -3.98), roll=tilt):
                P.box(-0.75, 0.75, -0.07, 0.07, 0.0, 0.03, wood, "board")
            with P.at((3.02, y, -6.7), yaw=90.0, roll=-tilt):
                P.box(-0.7, 0.7, -0.07, 0.07, 0.0, 0.03, wood, "board")
        P.hit(1.4, 2.5, FLOOR + 1.05, FLOOR + 2.0, -4.2, -4.0)
        P.hit(2.8, 3.0, FLOOR + 1.05, FLOOR + 2.0, -7.2, -6.2)
    P.box(-0.62, -0.5, FLOOR, FLOOR + 2.16, -4.22, -3.98, wood, "doorframe")
    P.box(0.5, 0.62, FLOOR, FLOOR + 2.16, -4.22, -3.98, wood, "doorframe")
    P.box(-0.62, 0.62, FLOOR + 2.1, FLOOR + 2.16, -4.22, -3.98, wood, "doorframe")

    # ---- Inside the shop: the counter, shelves along the back, one pulled over.
    with P.collide("Inside: counter, shelves, the office desk and cabinet"):
        with P.at((-3.5, FLOOR, -6.1)):
            P.box(-1.2, 1.2, 0.0, 0.95, -0.3, 0.3, wood, "counter", True)
            P.box(-1.25, 1.25, 0.95, 1.0, -0.35, 0.35, white, "counter_top")
            P.box(-1.2, -0.5, 1.0, 1.3, -0.34, -0.3, glass, "counter_screen")
        for x in (-3.7, -1.7):
            with P.at((x, FLOOR, -8.78)):
                shelf_unit(steel, white)
                P.hit(-0.9, 0.9, 0.0, 1.0, 0.0, 0.4, "metal")  # To the middle shelf: what lies on it can be reached
        colours = [dark, red, blue, yellow, green, white]
        goods(colours, [(-4.3, FLOOR + 0.11, -8.55, "can", 3), (-4.1, FLOOR + 0.11, -8.6, "can", 3), (-3.5, FLOOR + 0.555, -8.55, "tin", 1),
                        (-3.35, FLOOR + 0.555, -8.6, "tin", 1), (-3.0, FLOOR + 1.0, -8.55, "bottle", 2), (-4.2, FLOOR + 1.0, -8.6, "carton", 5),
                        (-2.3, FLOOR + 0.11, -8.6, "carton", 4), (-1.5, FLOOR + 0.555, -8.55, "can", 2), (-1.2, FLOOR + 0.555, -8.6, "bottle", 4),
                        (-2.0, FLOOR + 1.445, -8.6, "tin", 3), (-1.0, FLOOR + 1.0, -8.58, "tin", 1), (-3.9, FLOOR + 1.445, -8.6, "bottle", 0)])
        # A low display stand pulled over by the door, its goods across the floor.
        with P.at((-1.1, FLOOR, -5.5), yaw=100.0, pitch=-80.0):
            shelf_unit(steel, white, 0.9, 1.2, 0.35, 2)
        with P.at((-1.1, FLOOR, -5.5), yaw=100.0):
            P.hit(-0.45, 0.45, 0.0, 0.3, -1.2, 0.0, "metal")  # Low enough to step over
        goods(colours, [(-2.4, FLOOR, -7.3, "tin", 1), (-0.6, FLOOR, -7.6, "tin", 3), (-1.0, FLOOR, -5.4, "carton", 5), (-2.6, FLOOR, -5.0, "can", 2)])
        for x, z, yaw in ((-2.9, -7.0, 30.0), (-0.3, -6.9, 100.0)):
            with P.at((x, FLOOR + 0.05, z), yaw=yaw, roll=90.0):
                P.cyl((0.0, 0.0, 0.0), 0.05, 0.12, colours[2], 8, name="goods")

        # The office: a desk under the side window, a tall cabinet, a calendar, a fallen chair.
        with P.at((2.35, FLOOR, -6.7), yaw=90.0):
            P.box(-0.75, 0.75, 0.72, 0.76, -0.35, 0.35, wood, "desk")
            P.box(-0.75, -0.35, 0.0, 0.72, -0.33, 0.33, wood, "desk")
            P.box(0.7, 0.74, 0.0, 0.72, -0.33, 0.33, wood, "desk")
            P.hit(-0.75, 0.75, 0.0, 0.76, -0.35, 0.35)
            P.box(-0.2, 0.15, 0.76, 0.79, -0.15, 0.1, paper, "ledger")
        with P.at((1.3, FLOOR, -8.55)):
            P.box(-0.4, 0.4, 0.0, 1.8, -0.22, 0.22, steel, "cabinet", "metal")
            P.box(-0.38, -0.01, 0.05, 1.75, 0.22, 0.225, green, "cabinet_door")
            with P.at((0.38, 0.0, 0.22), yaw=-70.0):
                P.box(-0.37, 0.0, 0.05, 1.75, 0.0, 0.012, green, "cabinet_door")
        with P.at((1.5, FLOOR + 0.22, -5.6), yaw=40.0, roll=90.0):
            P.box(-0.22, 0.22, 0.0, 0.04, -0.22, 0.22, wood, "chair")
            P.box(-0.22, 0.22, 0.04, 0.5, -0.22, -0.19, wood, "chair")
            for x in (-0.2, 0.17):
                for z in (-0.2, 0.17):
                    P.box(x, x + 0.03, -0.42, 0.0, z, z + 0.03, steel, "chair")
        P.box(2.78, 2.795, FLOOR + 1.3, FLOOR + 1.8, -5.3, -4.9, paper, "calendar")
        P.box(-4.795, -4.78, FLOOR + 1.2, FLOOR + 2.0, -7.9, -7.3, paper, "poster")
        P.box(-4.795, -4.78, FLOOR + 1.3, FLOOR + 1.9, -7.0, -6.6, yellow, "poster")

    # ---- Outside the kiosk: drums, an air line, a bin, cartons, a broken pallet, litter.
    drum_blue = P.tex("gs_drum", "Rust004", 1.2, tint=(0.5, 0.6, 0.75), size=512)
    with P.collide("Outside: drums, the air tower, the bin, the pallets"):
        for x, z, mat in ((-8.6, -5.6, rust), (-7.9, -5.2, drum_blue), (-8.4, -4.7, rust)):
            with P.at((x, SLAB, z)):
                P.oil_drum(mat, steel)
                P.hit(-0.29, 0.29, 0.0, 0.88, -0.29, 0.29, "metal")
        with P.at((-7.2, SLAB, -6.4), yaw=35.0):
            P.oil_drum(drum_blue, steel, lying=True)
            P.hit(-0.44, 0.44, 0.0, 0.58, -0.29, 0.29, "metal")
        with P.at((3.9, SLAB, -4.3)):
            P.box(-0.2, 0.2, 0.0, 1.3, -0.15, 0.15, red, "air_tower", "metal")
            P.box(-0.16, 0.16, 0.9, 1.2, 0.15, 0.156, white, "air_dial")
            P.cyl((0.0, 1.3, 0.0), 0.05, 0.25, steel, 6, name="air_tower")
        with P.at((-5.6, SLAB, -3.6)):
            P.cyl((0.0, 0.0, 0.0), 0.22, 0.7, green, 10, top_radius=0.26, name="bin")
            P.hit(-0.24, 0.24, 0.0, 0.7, -0.24, 0.24, "metal")
        with P.at((5.2, SLAB, -6.3), yaw=12.0):
            P.pallet(wood)
            with P.at((0.0, 0.14, 0.0), yaw=8.0):
                P.pallet(wood)
            P.hit(-0.6, 0.6, 0.0, 0.3, -0.5, 0.5)
        with P.at((6.6, SLAB, -5.4), yaw=-50.0, roll=62.0):
            P.pallet(wood)
    for x, z, yaw, size in ((4.6, -4.9, 20.0, (0.5, 0.35, 0.4)), (4.2, -5.5, -35.0, (0.4, 0.3, 0.3)), (-6.4, -4.4, 60.0, (0.45, 0.3, 0.35))):
        with P.at((x, SLAB, z), yaw=yaw):
            P.cardboard_box(card, paper, size)
    with P.at((0.0, SLAB, 0.0)):
        P.litter([paper, card, white], [(-2.0, -2.5, 20, 0.3, 0.2, 0), (1.5, -3.0, 70, 0.25, 0.35, 1), (4.0, 1.0, 110, 0.4, 0.3, 2),
                                         (-6.0, 0.5, 45, 0.3, 0.2, 0), (7.5, 4.0, 10, 0.5, 0.3, 1), (-3.0, 6.5, 80, 0.2, 0.3, 0),
                                         (0.5, 7.8, 30, 0.35, 0.25, 2), (-9.0, -2.0, 60, 0.4, 0.3, 1), (2.6, -1.2, 140, 0.21, 0.3, 0)])
    with P.at((0.0, FLOOR, 0.0)):
        P.litter([paper, card], [(-3.6, -5.0, 15, 0.3, 0.21, 0), (-2.0, -5.6, 80, 0.21, 0.3, 0), (-0.4, -8.0, 40, 0.4, 0.3, 1),
                                 (1.6, -7.4, 10, 0.3, 0.21, 0), (2.2, -5.0, 65, 0.21, 0.3, 0)])


def build_door():
    """The kiosk's door: a steel frame with boarded-up glazing, 1.0 x 2.1 m."""
    steel = P.flat("gs_door_steel", (0.3, 0.32, 0.33), 0.45)
    board = P.flat("gs_door_board", (0.42, 0.34, 0.25), 0.8)
    dark = P.flat("gs_door_dark", (0.08, 0.08, 0.08), 0.4)
    with P.part("door_"):
        P.box(0.0, 1.0, -1.05, 1.05, -0.025, 0.025, steel, "panel")
        P.box(0.08, 0.92, -0.2, 0.95, -0.03, 0.03, board, "boards")
        P.box(0.08, 0.92, -0.95, -0.3, -0.03, 0.03, steel, "kick")
        P.box(0.86, 0.9, -0.12, 0.1, 0.03, 0.09, dark, "handle")
        P.box(0.86, 0.9, -0.12, 0.1, -0.09, -0.03, dark, "handle")


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    build_station()
    build_door()
    P.finish()


if __name__ == "__build__":
    build()
