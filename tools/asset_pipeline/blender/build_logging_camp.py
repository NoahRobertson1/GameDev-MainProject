"""Builds the logging camp (data/locations/logging_camp.json) for
export_model.py to export (the "logging_camp" entry in assets.json).

One model holds everything that never moves: an open-sided sawmill shed
with its saw bench, sawdust and stacked planks; two piles of felled logs; a
loaded log trailer; the loggers' cabin (one room, a stove, a table, shelves);
and a hunter's high seat at the edge of the yard, up a steep stair. Objects
named "door_*" make the cabin's door, a separate model (origin half-way up
its hinge edge, the panel along +X).

Game coordinates (metres, y up): the origin is on the ground in the middle
of the yard, and +Z faces the track the camp is reached by.

    shed       x -10..-2, z -6.5..-1.5: posts, a roof sloping to the back
    cabin      x -9..-4, z 3.2..6.8: floor 0.15 m up, plank walls 0.12 m thick,
               2.3 m to the eaves; its door (0.9 x 2.0 m) in the wall facing
               the yard (x = -4, z 4.4..5.3)
    log piles  x 2.5..7.5, z -6.4..-4.2 (lying along X), and x 6.9..8.9,
               z 1.8..6.4 (along Z)
    trailer    round (1.8, 3.6), turned 28 degrees
    high seat  platform x 10.2..11.8, z -0.3..1.3, 2.4 m up; its stair comes
               up from x = 8.1 (eight rises of 0.3 m)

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

FLOOR = 0.15
EAVES = 2.45
WALL = 0.12


def log(bark, end, length, radius, taper=0.85):
    """A felled log lying along X from the origin (its axis at height 0)."""
    P.cyl((0.0, 0.0, 0.0), radius, length, bark, 10, axis="x", top_radius=radius * taper, name="log", caps=False)
    P.cyl((-0.004, 0.0, 0.0), radius, 0.004, end, 10, axis="x", name="log_end")
    P.cyl((length, 0.0, 0.0), radius * taper, 0.004, end, 10, axis="x", name="log_end")


def log_pile(bark, end, post, length, rows=(4, 3, 2), radius=0.26):
    """Logs stacked along X between stakes, centred on the origin across Z."""
    width = rows[0] * radius * 2.0
    for row, count in enumerate(rows):
        y = radius + row * radius * 1.74
        for i in range(count):
            z = -(count - 1) * radius + i * radius * 2.0
            r = radius * (0.9 + 0.1 * ((i * 7 + row * 3) % 3) / 2.0)
            with P.at(((i * 5 + row) % 3 * 0.12 - 0.12, y, z), yaw=((i + row) % 3 - 1) * 0.8):
                log(bark, end, length, r)
    for x in (0.6, length - 0.6):
        for side in (-1.0, 1.0):
            P.box(x - 0.05, x + 0.05, 0.0, radius * 4.2, side * (width / 2 + 0.06) - 0.05, side * (width / 2 + 0.06) + 0.05, post, "stake")
    height = radius * 2.0 + (len(rows) - 1) * radius * 1.74
    P.hit(-0.15, length + 0.1, 0.0, height * 0.75, -width / 2 - 0.1, width / 2 + 0.1)


def build_camp():
    bark = P.tex("lc_bark", "Bark014", 1.2, size=512)
    siding = P.tex("lc_siding", "WoodSiding008", 2.0, tint=(0.78, 0.72, 0.64))
    planks = P.tex("lc_planks", "Planks037A", 1.5, size=512)
    fresh = P.tex("lc_fresh", "Planks037A", 1.5, tint=(1.0, 0.9, 0.7), size=512)   # Newly sawn
    roofing = P.tex("lc_roof", "CorrugatedSteel006A", 2.0, tint=(0.55, 0.5, 0.45), size=512)
    rust = P.tex("lc_rust", "Rust004", 1.5, size=512)
    end = P.flat("lc_end", (0.62, 0.5, 0.33), 0.8)
    sawdust = P.flat("lc_sawdust", (0.66, 0.55, 0.36), 0.95)
    dark = P.flat("lc_dark", (0.07, 0.07, 0.07), 0.5)
    steel = P.flat("lc_steel", (0.4, 0.41, 0.42), 0.35)
    green = P.flat("lc_green", (0.18, 0.28, 0.18))
    paper = P.flat("lc_paper", (0.72, 0.7, 0.62), 0.9)
    glass = P.flat("lc_glass", (0.2, 0.25, 0.25), 0.15)
    blanket = P.flat("lc_blanket", (0.3, 0.2, 0.18), 0.9)
    enamel = P.flat("lc_enamel", (0.7, 0.7, 0.66), 0.4)

    # ---- The sawmill shed: posts, a roof sloping to the back, the back boarded half-way up.
    with P.collide("The shed: posts and its back wall"):
        for x in (-9.8, -6.0, -2.2):
            P.box(x - 0.09, x + 0.09, 0.0, 3.0, -1.69, -1.51, planks, "shed_post", True)
            P.box(x - 0.09, x + 0.09, 0.0, 2.3, -6.49, -6.31, planks, "shed_post", True)
        P.box(-9.9, -2.1, 0.3, 1.5, -6.44, -6.4, planks, "shed_back", True)
    P.box(-10.0, -2.0, 2.92, 3.06, -1.72, -1.5, planks, "shed_beam")
    P.box(-10.0, -2.0, 2.22, 2.36, -6.5, -6.28, planks, "shed_beam")
    for x in (-9.8, -7.9, -6.0, -4.1, -2.2):
        P.solid([(x - 0.05, 2.9, -1.4), (x + 0.05, 2.9, -1.4), (x + 0.05, 2.2, -6.6), (x - 0.05, 2.2, -6.6),
                 (x - 0.05, 3.04, -1.4), (x + 0.05, 3.04, -1.4), (x + 0.05, 2.34, -6.6), (x - 0.05, 2.34, -6.6)], planks, "shed_rafter")
    P.solid([(-10.4, 3.1, -1.0), (-1.6, 3.1, -1.0), (-1.6, 2.29, -7.0), (-10.4, 2.29, -7.0),
             (-10.4, 3.15, -1.0), (-1.6, 3.15, -1.0), (-1.6, 2.34, -7.0), (-10.4, 2.34, -7.0)], roofing, "shed_roof")

    with P.collide("In the shed: the saw bench, planks, off-cuts, the workbench"):
        # The saw bench: a long table, the blade up through a slot, a log half-way through.
        with P.at((-6.4, 0.0, -3.8)):
            P.box(-2.0, 2.0, 0.78, 0.86, -0.5, 0.5, planks, "saw_table")
            for x in (-1.85, 1.75):
                for z in (-0.42, 0.34):
                    P.box(x, x + 0.1, 0.0, 0.78, z, z + 0.08, planks, "saw_leg")
            P.box(-1.9, 1.9, 0.3, 0.38, -0.04, 0.04, planks, "saw_rail")
            P.cyl((0.3, 0.8, -0.006), 0.36, 0.012, steel, 20, axis="z", name="saw_blade")
            P.cyl((0.3, 0.8, -0.03), 0.07, 0.06, dark, 8, axis="z", name="saw_hub")
            P.box(-0.1, 0.7, 0.3, 0.7, -0.3, -0.12, rust, "saw_motor")
            P.cyl((0.3, 0.5, -0.12), 0.1, 0.1, rust, 8, axis="z", name="saw_pulley")
            with P.at((-1.9, 1.06, 0.22)):
                log(bark, end, 2.3, 0.2, 0.92)
            P.box(-2.0, 2.0, 0.86, 0.9, 0.44, 0.5, planks, "saw_fence")
            P.hit(-2.0, 2.0, 0.0, 0.86, -0.5, 0.5)
        # Sawdust, heaped under and beside the bench.
        P.cyl((-6.0, 0.0, -3.0), 0.9, 0.35, sawdust, 10, top_radius=0.15, name="sawdust")
        P.cyl((-7.0, 0.0, -4.6), 0.6, 0.22, sawdust, 9, top_radius=0.1, name="sawdust")
        P.cyl((-5.5, 0.0, -3.9), 0.5, 0.18, sawdust, 8, top_radius=0.1, name="sawdust")
        # Sawn planks stacked on bearers, with sticks between the layers.
        with P.at((-3.4, 0.0, -4.4), yaw=90.0):
            for z in (-0.9, 0.9):
                P.box(-0.5, 0.5, 0.0, 0.1, z - 0.05, z + 0.05, planks, "bearer")
            for layer in range(5):
                y = 0.1 + layer * 0.075
                for i in range(4):
                    x = -0.46 + i * 0.24
                    if layer == 4 and i > 1:
                        continue
                    P.box(x, x + 0.2, y, y + 0.045, -1.5 + (i % 2) * 0.06, 1.5 - ((i + layer) % 3) * 0.05, fresh, "sawn_plank")
            P.hit(-0.5, 0.5, 0.0, 0.48, -1.5, 1.5)
        # Slabs and off-cuts thrown in a heap by the back wall.
        for i, (x, z, yaw, tilt) in enumerate(((-9.2, -5.6, 10.0, 8.0), (-9.0, -5.3, -20.0, 14.0), (-8.6, -5.8, 35.0, 5.0), (-9.3, -5.0, 60.0, 18.0),
                                                 (-8.4, -5.2, -45.0, 10.0))):
            with P.at((x, 0.06 + i * 0.05, z), yaw=yaw, roll=tilt):
                P.box(-0.7, 0.7, 0.0, 0.05, -0.1, 0.1, bark if i % 2 else fresh, "offcut")
        P.hit(-9.8, -8.0, 0.0, 0.35, -6.1, -4.8)
        # A workbench at the end with a vice and tins.
        with P.at((-9.3, 0.0, -2.6), yaw=90.0):
            P.box(-0.8, 0.8, 0.82, 0.88, -0.35, 0.35, planks, "workbench")
            for x in (-0.75, 0.67):
                for z in (-0.3, 0.22):
                    P.box(x, x + 0.08, 0.0, 0.82, z, z + 0.08, planks, "workbench")
            P.box(-0.75, 0.75, 0.2, 0.24, -0.3, 0.3, planks, "workbench")
            P.hit(-0.8, 0.8, 0.0, 0.88, -0.35, 0.35)
            P.box(0.4, 0.6, 0.88, 1.02, -0.3, -0.1, rust, "vice")
            P.cyl((-0.3, 0.88, 0.1), 0.06, 0.14, green, 8, name="tin")
            P.cyl((-0.5, 0.88, -0.1), 0.05, 0.11, rust, 8, name="tin")
            P.cyl((0.0, 0.24, 0.0), 0.12, 0.3, rust, 8, name="oil_can")
        # A two-man saw and a cant hook leaning on a post.
        with P.at((-2.35, 0.0, -1.9), roll=8.0):
            P.box(-0.01, 0.01, 0.1, 1.9, -0.08, 0.08, steel, "crosscut_saw")
            P.cyl((0.0, 1.9, -0.08), 0.02, 0.2, planks, 6, name="saw_handle")
            P.cyl((0.0, 0.0, -0.08), 0.02, 0.2, planks, 6, name="saw_handle")

    # ---- Felled logs, stacked.
    with P.collide("The log piles"):
        with P.at((2.5, 0.0, -5.3)):
            log_pile(bark, end, planks, 5.0)
        with P.at((7.9, 0.0, 6.4), yaw=90.0):
            log_pile(bark, end, planks, 4.6, rows=(4, 3), radius=0.24)
        # A few rolled off, lying where they stopped.
        for x, z, yaw, length in ((1.6, -2.6, 14.0, 4.2), (4.4, -1.8, -20.0, 3.6)):
            with P.at((x, 0.22, z), yaw=yaw):
                log(bark, end, length, 0.22)
                P.hit(0.0, length, -0.22, 0.2, -0.22, 0.22)

    # ---- The log trailer: a flat bed on one axle, its drawbar on a stand, three logs chained down.
    with P.collide("The trailer"):
        with P.at((1.8, 0.0, 3.6), yaw=28.0):
            P.box(-2.0, 2.0, 0.78, 0.9, -0.9, 0.9, planks, "trailer_bed")
            P.box(-2.0, 2.0, 0.66, 0.78, -0.75, -0.63, rust, "trailer_frame")
            P.box(-2.0, 2.0, 0.66, 0.78, 0.63, 0.75, rust, "trailer_frame")
            P.box(2.0, 3.3, 0.68, 0.78, -0.06, 0.06, rust, "trailer_drawbar")
            P.cyl((3.1, 0.0, 0.0), 0.03, 0.68, rust, 6, name="trailer_stand")
            P.box(2.96, 3.24, 0.0, 0.03, -0.14, 0.14, rust, "trailer_stand")
            for side in (-1.0, 1.0):
                P.cyl((-0.5, 0.45, side * 0.82 - 0.11), 0.45, 0.22, dark, 14, axis="z", name="trailer_wheel")
                P.cyl((-0.5, 0.45, side * 0.82 - 0.12 if side < 0 else side * 0.82 + 0.1), 0.2, 0.02, rust, 10, axis="z", name="trailer_hub")
                for x in (-1.8, 1.7):
                    P.box(x, x + 0.08, 0.9, 1.7, side * 0.86 - 0.04, side * 0.86 + 0.04, rust, "trailer_stake")
            P.cyl((-0.5, 0.45, -0.75), 0.04, 1.5, rust, 6, axis="z", name="trailer_axle")
            for i, (z, y, r) in enumerate(((-0.45, 1.13, 0.23), (0.05, 1.12, 0.22), (0.5, 1.11, 0.21))):
                with P.at((-2.3, y, z)):
                    log(bark, end, 4.4, r)
            with P.at((-2.2, 1.5, -0.2), yaw=1.5):
                log(bark, end, 4.2, 0.2)
            for x in (-1.2, 1.2):
                P.box(x - 0.02, x + 0.02, 0.9, 1.72, -0.86, 0.86, dark, "trailer_chain")
            P.hit(-2.3, 2.1, 0.0, 1.7, -0.95, 0.95, "metal")
            P.hit(2.1, 3.3, 0.0, 0.8, -0.15, 0.15, "metal")

    # ---- The cabin: one room of planks under a tin gable roof.
    with P.collide("The cabin: floor, walls (its door and window left open)"):
        P.box(-9.0, -4.0, -0.3, FLOOR, 3.2, 6.8, planks, "cabin_floor")
        P.hit(-9.0, -4.0, 0.0, FLOOR, 3.2, 6.8)
        P.box(-3.98, -3.4, 0.0, FLOOR * 0.5, 4.3, 5.4, planks, "cabin_step")
        P.wall(-9.0, 6.74, -4.0, 6.74, FLOOR, EAVES, WALL, siding, [(1.6, 2.7, FLOOR + 1.0, FLOOR + 1.9)])
        P.wall(-9.0, 3.26, -4.0, 3.26, FLOOR, EAVES, WALL, siding)
        P.wall(-8.94, 3.32, -8.94, 6.68, FLOOR, EAVES, WALL, siding)
        P.wall(-4.06, 3.32, -4.06, 6.68, FLOOR, EAVES, WALL, siding, [(1.08, 1.98, FLOOR, FLOOR + 2.0)])
    ridge = EAVES + 1.0
    for x0, x1 in ((-9.0, -8.88), (-4.12, -4.0)):
        P.prism([(3.2, EAVES), (6.8, EAVES), (5.0, ridge)], x0, x1, siding, "cabin_gable", plane="zy")
    for side in (-1.0, 1.0):
        corners = [(-9.3, EAVES - 0.14, 5.0 + side * 2.1), (-3.7, EAVES - 0.14, 5.0 + side * 2.1), (-3.7, ridge + 0.03, 5.0), (-9.3, ridge + 0.03, 5.0)]
        if side < 0:
            corners = [corners[3], corners[2], corners[1], corners[0]]
        P.solid(corners + [(x, y + 0.05, z) for x, y, z in corners], roofing, "cabin_roof")
    P.box(-9.0, -4.0, EAVES - 0.06, EAVES + 0.06, 4.94, 5.06, planks, "cabin_tie")
    # Window frame with a cracked pane, door frame.
    P.box(-7.44, -6.26, FLOOR + 0.96, FLOOR + 1.0, 6.66, 6.84, planks, "cabin_sill")
    P.box(-6.86, -6.82, FLOOR + 1.0, FLOOR + 1.9, 6.72, 6.76, planks, "cabin_mullion")
    P.box(-7.4, -6.86, FLOOR + 1.0, FLOOR + 1.9, 6.735, 6.745, glass, "cabin_pane")
    for z0, z1 in ((4.3, 4.4), (5.3, 5.4)):
        P.box(-4.14, -3.98, FLOOR, FLOOR + 2.06, z0, z1, planks, "cabin_doorframe")
    P.box(-4.14, -3.98, FLOOR + 2.0, FLOOR + 2.06, 4.3, 5.4, planks, "cabin_doorframe")

    with P.collide("In the cabin: the stove, the table, the bunk's frame, shelves"):
        # The stove in the far corner, its pipe out through the roof.
        with P.at((-8.4, FLOOR, 3.8)):
            P.cyl((0.0, 0.12, 0.0), 0.26, 0.6, rust, 12, name="stove")
            for a in range(3):
                P.cyl((0.2 * math.cos(a * 2.094), 0.0, 0.2 * math.sin(a * 2.094)), 0.02, 0.12, dark, 5, name="stove_leg")
            P.box(0.24, 0.27, 0.25, 0.5, -0.1, 0.1, dark, "stove_door")
            P.cyl((0.0, 0.72, 0.0), 0.06, 2.9, rust, 8, name="stove_pipe")
            P.cyl((0.0, 3.6, 0.0), 0.1, 0.06, rust, 8, name="stove_cap")
            P.hit(-0.27, 0.27, 0.0, 0.75, -0.27, 0.27, "metal")
        # The table under the window, with what was on it, and two stools.
        with P.at((-6.8, FLOOR, 6.2)):
            P.box(-0.7, 0.7, 0.72, 0.76, -0.35, 0.35, planks, "table")
            for x in (-0.64, 0.58):
                for z in (-0.3, 0.24):
                    P.box(x, x + 0.06, 0.0, 0.72, z, z + 0.06, planks, "table")
            P.hit(-0.7, 0.7, 0.0, 0.76, -0.35, 0.35)
            P.cyl((-0.4, 0.76, 0.1), 0.04, 0.09, enamel, 8, name="mug")
            P.cyl((0.45, 0.76, 0.15), 0.1, 0.03, enamel, 10, name="plate")
            P.cyl((0.1, 0.76, 0.2), 0.035, 0.2, green, 8, name="bottle")
            P.box(-0.2, 0.05, 0.76, 0.765, -0.25, -0.05, paper, "paper")
        for x, z, tipped in ((-6.3, 5.5, False), (-7.5, 5.4, True)):
            with P.at((x, FLOOR + (0.16 if tipped else 0.0), z), yaw=30.0, roll=90.0 if tipped else 0.0):
                P.cyl((0.0, 0.4, 0.0), 0.16, 0.04, planks, 8, name="stool")
                for a in range(3):
                    P.cyl((0.11 * math.cos(a * 2.094), 0.0, 0.11 * math.sin(a * 2.094)), 0.02, 0.4, planks, 5, name="stool")
        # A plank bunk along the back wall, a blanket thrown on it.
        with P.at((-5.6, FLOOR, 3.75)):
            P.box(-1.0, 1.0, 0.36, 0.42, -0.4, 0.4, planks, "bunk")
            for x in (-0.98, 0.9):
                P.box(x, x + 0.08, 0.0, 0.7, -0.4, 0.4, planks, "bunk")
            P.box(-0.9, 0.9, 0.42, 0.5, -0.36, 0.36, blanket, "bunk_mattress")
            P.box(-0.9, -0.45, 0.5, 0.56, -0.3, 0.3, enamel, "bunk_pillow")
            P.hit(-1.0, 1.0, 0.0, 0.5, -0.4, 0.4)
        # Shelves on the end wall, with tins; coats on pegs by the door.
        for y in (1.2, 1.6):
            P.box(-8.88, -8.66, FLOOR + y, FLOOR + y + 0.03, 4.6, 6.4, planks, "shelf")
        for z, y, mat in ((4.8, 1.23, green), (5.1, 1.23, rust), (5.9, 1.23, enamel), (5.0, 1.63, rust), (6.1, 1.63, green)):
            P.cyl((-8.77, FLOOR + y, z), 0.05, 0.12, mat, 8, name="tin")
        P.box(-4.14, -4.12, FLOOR + 1.0, FLOOR + 1.7, 5.7, 6.1, dark, "coat")
        P.box(-4.14, -4.12, FLOOR + 1.1, FLOOR + 1.7, 6.2, 6.5, green, "coat")
    with P.at((0.0, FLOOR, 0.0)):
        P.litter([paper], [(-6.0, 4.8, 20, 0.3, 0.21, 0), (-7.6, 4.3, 70, 0.21, 0.3, 0)])

    # Firewood stacked under the eaves, a sawhorse with a log on it, a chopping area.
    with P.collide("Outside the cabin: firewood, the sawhorse"):
        for i in range(24):
            with P.at((-8.6 + (i % 8) * 0.14, 0.07 + (i // 8) * 0.13, 7.2)):
                P.cyl((0.0, 0.0, -0.22), 0.065, 0.45, bark if i % 3 else fresh, 6, axis="z", name="firewood")
        P.hit(-8.7, -7.5, 0.0, 0.42, 6.95, 7.45)
        with P.at((-2.6, 0.0, 6.4), yaw=-25.0):
            for x in (-0.5, 0.5):
                with P.at((x, 0.0, 0.0)):
                    for tilt in (-20.0, 20.0):
                        with P.at((0.0, 0.0, 0.0), pitch=tilt):
                            P.box(-0.03, 0.03, 0.0, 1.0, -0.03, 0.03, planks, "sawhorse")
            P.box(-0.6, 0.6, 0.45, 0.5, -0.03, 0.03, planks, "sawhorse")
            with P.at((-0.9, 0.98, 0.0)):
                log(bark, end, 1.9, 0.13)
            P.hit(-0.7, 0.7, 0.0, 1.0, -0.3, 0.3)

    # ---- Fuel for the saw: drums on a rack by the shed.
    with P.collide("Fuel drums"):
        for x, mat in ((-1.2, rust), (-0.5, P.tex("lc_drum", "Rust004", 1.2, tint=(0.7, 0.55, 0.3), size=512))):
            with P.at((x, 0.0, -6.0)):
                P.oil_drum(mat, steel)
                P.hit(-0.29, 0.29, 0.0, 0.88, -0.29, 0.29, "metal")
        with P.at((0.4, 0.0, -6.3), yaw=70.0):
            P.oil_drum(rust, steel, lying=True)
            P.hit(-0.44, 0.44, 0.0, 0.58, -0.29, 0.29, "metal")

    # ---- The high seat: a platform on four legs at the yard's edge, up a steep stair.
    with P.collide("The high seat: its stair (eight steps), platform, legs and rails"):
        with P.at((11.0, 0.0, 0.5)):
            for x in (-0.75, 0.75):
                for z in (-0.75, 0.75):
                    P.box(x - 0.07, x + 0.07, 0.0, 3.5 if x > 0 else 2.4, z - 0.07, z + 0.07, planks, "seat_leg", True)
            P.box(-0.8, 0.8, 2.3, 2.4, -0.8, 0.8, planks, "seat_floor", True)
            # Cross braces.
            for z in (-0.75, 0.75):
                P.solid([(-0.75, 0.2, z + 0.03), (-0.65, 0.2, z + 0.03), (-0.65, 0.2, z - 0.03), (-0.75, 0.2, z - 0.03),
                         (0.65, 2.2, z + 0.03), (0.75, 2.2, z + 0.03), (0.75, 2.2, z - 0.03), (0.65, 2.2, z - 0.03)], planks, "seat_brace")
            # Rails on three sides, a little roof of tin on the two tall legs' side.
            P.box(0.7, 0.8, 3.3, 3.38, -0.8, 0.8, planks, "seat_rail", True)
            P.box(0.72, 0.78, 2.4, 3.3, -0.8, 0.8, planks, "seat_back")
            P.hit(0.7, 0.8, 2.4, 3.4, -0.8, 0.8)
            for z in (-0.8, 0.72):
                P.box(-0.8, 0.8, 3.22, 3.3, z, z + 0.08, planks, "seat_rail")
                P.hit(-0.8, 0.8, 2.4, 3.3, z, z + 0.08)
            P.solid([(-0.9, 3.75, 0.95), (0.95, 3.5, 0.95), (0.95, 3.5, -0.95), (-0.9, 3.75, -0.95),
                     (-0.9, 3.79, 0.95), (0.95, 3.54, 0.95), (0.95, 3.54, -0.95), (-0.9, 3.79, -0.95)], roofing, "seat_roof")
            for z in (-0.75, 0.75):
                P.box(-0.82, -0.68, 2.4, 3.75, z - 0.05, z + 0.05, planks, "seat_post")
            # Short rails either side of the stair's head, so the only way off is down it.
            for z0, z1 in ((-0.8, -0.42), (0.42, 0.8)):
                P.box(-0.8, -0.74, 3.22, 3.3, z0, z1, planks, "seat_rail")
                P.box(-0.8, -0.74, 2.8, 2.86, z0, z1, planks, "seat_rail")
                P.hit(-0.8, -0.72, 2.4, 3.3, z0, z1)
            # A bench to sit on.
            P.box(0.25, 0.7, 2.82, 2.86, -0.6, 0.6, planks, "seat_bench")
            # The stair: eight rises of 0.3 m, 0.8 m wide, each step solid to the ground.
            for step in range(8):
                x1 = -0.8 - step * 0.3
                height = 2.4 - (step + 1) * 0.3
                if height <= 0.0:
                    break
                P.box(x1 - 0.3, x1, height - 0.05, height, -0.4, 0.4, planks, "seat_step")
                P.hit(x1 - 0.3, x1, 0.0, height, -0.4, 0.4)
            for z in (-0.43, 0.4):
                P.solid([(-3.2, 0.0, z + 0.03), (-3.05, 0.0, z + 0.03), (-3.05, 0.0, z), (-3.2, 0.0, z),
                         (-0.95, 2.25, z + 0.03), (-0.8, 2.25, z + 0.03), (-0.8, 2.25, z), (-0.95, 2.25, z)], planks, "seat_stringer")

    # ---- A fire ring's ashes, and a bench of a split log beside it.
    P.cyl((2.2, 0.0, 0.2), 0.5, 0.03, dark, 10, name="ashes")
    with P.collide("The split-log bench by the fire"):
        with P.at((2.0, 0.0, -0.9), yaw=8.0):
            P.box(-0.9, 0.9, 0.34, 0.42, -0.15, 0.15, fresh, "log_bench")
            for x in (-0.7, 0.7):
                P.cyl((x, 0.0, 0.0), 0.12, 0.34, bark, 8, name="log_bench")
            P.hit(-0.9, 0.9, 0.0, 0.42, -0.15, 0.15)


def build_door():
    """The cabin's door, 0.9 x 2.0 m: planks on ledges."""
    board = P.flat("lc_door_board", (0.36, 0.29, 0.22), 0.85)
    ledge = P.flat("lc_door_ledge", (0.27, 0.22, 0.17), 0.85)
    iron = P.flat("lc_door_iron", (0.1, 0.1, 0.1), 0.5)
    with P.part("door_"):
        for i in range(5):
            P.box(i * 0.18, i * 0.18 + 0.175, -1.0, 1.0, -0.02, 0.02, board, "plank")
        for y in (-0.75, 0.75):
            P.box(0.04, 0.86, y - 0.06, y + 0.06, 0.02, 0.05, ledge, "ledge")
        P.solid([(0.08, -0.69, 0.05), (0.22, -0.69, 0.05), (0.22, -0.69, 0.02), (0.08, -0.69, 0.02),
                 (0.68, 0.69, 0.05), (0.82, 0.69, 0.05), (0.82, 0.69, 0.02), (0.68, 0.69, 0.02)], ledge, "brace")
        P.box(0.78, 0.82, -0.08, 0.06, 0.05, 0.1, iron, "latch")
        P.box(0.78, 0.82, -0.08, 0.06, -0.08, -0.02, iron, "latch")


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    build_camp()
    build_door()
    P.finish()


if __name__ == "__build__":
    build()
