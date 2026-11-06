"""Builds the hunter's hut and its cot (the safe location near the start of
the sample region: data/locations/hunters_hut.json) for export_model.py to
export (the "hunters_hut" entry in assets.json).

A small plank shed with a lean-to roof of rusty corrugated sheet, an open
doorway (its door long gone) and a boarded-up window, on a low plank
floor. Inside, against the back wall, an army cot: a wooden frame with
olive canvas stretched over it and a grey blanket folded at its foot.

Laid out in game coordinates (metres, y up, +Z towards the doorway) with
the origin on the ground under the middle of the hut; it matches the
collision boxes in the location file:

    footprint 3.2 x 2.6 m, floor 0.18 m up, walls 0.1 m thick, 2.5 m high
    at the front and 2.05 m at the back, doorway 0.8 x 1.85 m.

Objects named "cot_*" make the separate cot model, its origin on the floor
under its middle and its length along X (1.9 x 0.7 m, 0.42 m high).

Uses build_farmhouse.py's helpers. Runs inside Blender with TEXTURES set to
the folder holding the AmbientCG downloads (assets_src/ambientcg).
"""

import importlib.util
from pathlib import Path


def load_farmhouse_helpers():
    spec = importlib.util.spec_from_file_location("build_farmhouse", Path(__file__).with_name("build_farmhouse.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


house = load_farmhouse_helpers()
house.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
box, solid, material = house.box, house.solid, house.material

FLOOR = 0.18
HALF_X = 1.6
HALF_Z = 1.3
WALL = 0.1
FRONT_TOP = 2.5
BACK_TOP = 2.05
DOOR_LEFT, DOOR_RIGHT, DOOR_TOP = -1.05, -0.25, FLOOR + 1.85

COT_LENGTH, COT_WIDTH, COT_HEIGHT = 1.9, 0.7, 0.42


def wall_top(z):
    """Height of the top of the walls at z (the roof slopes down to the back)."""
    t = (z + HALF_Z) / (2.0 * HALF_Z)
    return BACK_TOP + (FRONT_TOP - BACK_TOP) * t


def side_wall(name, x0, x1, mat):
    """A side wall from the back to the front, its top following the roof."""
    z0, z1 = -HALF_Z + WALL, HALF_Z - WALL
    bottom = [(x0, FLOOR, z1), (x1, FLOOR, z1), (x1, FLOOR, z0), (x0, FLOOR, z0)]
    top = [(x0, wall_top(z1), z1), (x1, wall_top(z1), z1), (x1, wall_top(z0), z0), (x0, wall_top(z0), z0)]
    return solid(name, bottom + top, mat)


def build_hut():
    siding = material("hut_siding", "WoodSiding008", 2.0, tint=(0.95, 0.92, 0.86))  # A little greyer than the farmhouse
    roof = material("hut_roof", "CorrugatedSteel006A", 2.0, tint=(0.55, 0.5, 0.44))
    planks = material("hut_planks", "Planks037A", 2.0)
    trim = material("hut_trim", "Planks037A", 2.0, tint=(0.62, 0.58, 0.52))
    dark = material("hut_dark", "Planks037A", 2.0, tint=(0.08, 0.07, 0.06))

    # The floor: planks on a low frame.
    box("floor", -HALF_X, HALF_X, 0.0, FLOOR, -HALF_Z, HALF_Z, planks)

    # Walls; the front one has the doorway, the right one a boarded window.
    box("wall_back", -HALF_X, HALF_X, FLOOR, BACK_TOP, -HALF_Z, -HALF_Z + WALL, siding)
    side_wall("wall_left", -HALF_X, -HALF_X + WALL, siding)
    side_wall("wall_right", HALF_X - WALL, HALF_X, siding)
    box("wall_front_left", -HALF_X, DOOR_LEFT, FLOOR, FRONT_TOP, HALF_Z - WALL, HALF_Z, siding)
    box("wall_front_right", DOOR_RIGHT, HALF_X, FLOOR, FRONT_TOP, HALF_Z - WALL, HALF_Z, siding)
    box("wall_front_lintel", DOOR_LEFT, DOOR_RIGHT, DOOR_TOP, FRONT_TOP, HALF_Z - WALL, HALF_Z, siding)

    # Door frame (the door itself is gone).
    box("doorframe_left", DOOR_LEFT - 0.08, DOOR_LEFT, FLOOR, DOOR_TOP + 0.08, HALF_Z, HALF_Z + 0.04, trim)
    box("doorframe_right", DOOR_RIGHT, DOOR_RIGHT + 0.08, FLOOR, DOOR_TOP + 0.08, HALF_Z, HALF_Z + 0.04, trim)
    box("doorframe_top", DOOR_LEFT - 0.08, DOOR_RIGHT + 0.08, DOOR_TOP, DOOR_TOP + 0.08, HALF_Z, HALF_Z + 0.04, trim)

    # A small window in the right wall, boarded over.
    sill, width, height = FLOOR + 1.0, 0.6, 0.5
    centre = (HALF_X, sill + height * 0.5, -0.1)
    house.board("window_hole", centre, width, height, 0.02, 0.0, "x+", dark)
    for plank, (fraction, tilt) in enumerate(((0.25, 0.1), (0.7, -0.15))):
        house.board(f"window_plank_{plank}", (centre[0], sill + height * fraction, centre[2]), width + 0.2, 0.13, 0.07, tilt, "x+", planks)

    # Corner posts.
    for x in (-HALF_X - 0.02, HALF_X - 0.08):
        for z in (-HALF_Z - 0.02, HALF_Z - 0.08):
            box(f"corner_{x:+.0f}_{z:+.0f}", x, x + 0.1, FLOOR, wall_top(z + 0.05), z, z + 0.1, trim)

    # The roof: one corrugated sheet sloping to the back, overhanging all round.
    overhang, thickness = 0.3, 0.06
    slope = (FRONT_TOP - BACK_TOP) / (2.0 * HALF_Z)
    x0, x1 = -HALF_X - overhang, HALF_X + overhang
    z0, z1 = -HALF_Z - overhang, HALF_Z + overhang
    y0, y1 = BACK_TOP - overhang * slope + 0.02, FRONT_TOP + overhang * slope + 0.02
    bottom = [(x0, y1, z1), (x1, y1, z1), (x1, y0, z0), (x0, y0, z0)]
    solid("roof", bottom + [(x, y + thickness, z) for x, y, z in bottom], roof)
    # Beams under it, front and back.
    box("beam_front", -HALF_X - 0.1, HALF_X + 0.1, FRONT_TOP - 0.1, FRONT_TOP + 0.02, HALF_Z - 0.02, HALF_Z + 0.1, trim)
    box("beam_back", -HALF_X - 0.1, HALF_X + 0.1, BACK_TOP - 0.1, BACK_TOP + 0.02, -HALF_Z - 0.1, -HALF_Z + 0.02, trim)


def build_cot():
    frame = material("cot_frame", "Planks037A", 1.0, tint=(0.55, 0.5, 0.42))
    canvas = material("cot_canvas", "Fabric061", 0.6, tint=(0.42, 0.44, 0.3))  # Olive drab
    blanket = material("cot_blanket", "Fabric061", 0.4, tint=(0.38, 0.36, 0.34))
    half_l, half_w = COT_LENGTH * 0.5, COT_WIDTH * 0.5
    rail = 0.045
    top = COT_HEIGHT

    # Legs at the corners, and stretchers between them low down.
    for x in (-half_l + 0.06, half_l - 0.06 - rail):
        for z in (-half_w, half_w - rail):
            box(f"cot_leg_{x:+.1f}_{z:+.1f}", x, x + rail, 0.0, top - 0.02, z, z + rail, frame)
        box(f"cot_stretcher_{x:+.1f}", x, x + rail, 0.08, 0.12, -half_w, half_w, frame)
    # Side rails the canvas is laced to, and the end bars.
    for z in (-half_w, half_w - rail):
        box(f"cot_rail_{z:+.1f}", -half_l, half_l, top - 0.06, top, z, z + rail, frame)
    for x in (-half_l, half_l - rail):
        box(f"cot_end_{x:+.1f}", x, x + rail, top - 0.06, top - 0.01, -half_w + rail, half_w - rail, frame)
    # The canvas, slung a little below the rails.
    box("cot_canvas", -half_l + 0.03, half_l - 0.03, top - 0.035, top - 0.02, -half_w + 0.03, half_w - 0.03, canvas)
    # A blanket folded at the foot.
    box("cot_blanket", half_l - 0.62, half_l - 0.08, top - 0.02, top + 0.06, -half_w + 0.06, half_w - 0.06, blanket)


def build():
    house.clear_scene()
    build_hut()
    build_cot()


# export_model.py runs this script as __build__.
if __name__ == "__build__":
    build()
