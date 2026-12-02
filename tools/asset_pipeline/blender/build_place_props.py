"""Builds the small things the roadside places share (the "place_props"
entry in assets.json): containers to look in, each a body and a lid, and a
few things to eat and drink (data/items.json).

Each model is made round the origin and picked out by its name's prefix:

    footlocker_body_* / footlocker_lid_*   an olive steel trunk, 0.8 x 0.3 x 0.42 m without its lid
    toolbox_body_* / toolbox_lid_*         a red steel toolbox, 0.52 x 0.17 x 0.22 m
    freezer_body_* / freezer_lid_*         a shop's chest freezer, 1.3 x 0.8 x 0.65 m
    carton_body_* / carton_lid_*           a cardboard box, 0.5 x 0.34 x 0.4 m
    chocolate_*, soda_*, crackers_*, milk_*   loot: a bar of chocolate, a bottle of lemonade,
                                           a packet of crackers, a tin of condensed milk

A container's body stands on the origin with its front towards +Z; its lid's
origin is its hinge, the bottom back edge (which sits on the middle of the
body's top back edge: the location file's default hinge), and it lies
towards +Z. Loot rests on the origin.

Plain colours only (see places.py): these are loaded once each, but drawn
small, and textures would cost more than they show.
"""

import importlib.util
from pathlib import Path


def _load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


P = _load("places")


def chest(prefix, size, lid_height, body, lid, trim, wall=0.02, handles=True, latches=2):
    """An open-topped box and its lid."""
    sx, sy, sz = size
    hx, hz = sx / 2, sz / 2
    with P.part(prefix + "_body_"):
        P.box(-hx, hx, 0.0, wall, -hz, hz, body)
        P.box(-hx, hx, wall, sy, -hz, -hz + wall, body)
        P.box(-hx, hx, wall, sy, hz - wall, hz, body)
        P.box(-hx, -hx + wall, wall, sy, -hz + wall, hz - wall, body)
        P.box(hx - wall, hx, wall, sy, -hz + wall, hz - wall, body)
        if handles:
            for x in (-hx - 0.012, hx):
                P.box(x, x + 0.012, sy * 0.55, sy * 0.7, -0.07, 0.07, trim)
        for i in range(latches):
            x = -hx * 0.55 + i * hx * 1.1 if latches > 1 else 0.0
            P.box(x - 0.025, x + 0.025, sy - 0.07, sy, hz, hz + 0.01, trim)
    with P.part(prefix + "_lid_"):
        P.box(-hx - 0.004, hx + 0.004, 0.0, lid_height, -0.004, sz + 0.004, lid)
        for i in range(latches):
            x = -hx * 0.55 + i * hx * 1.1 if latches > 1 else 0.0
            P.box(x - 0.025, x + 0.025, 0.0, lid_height * 0.8, sz + 0.004, sz + 0.012, trim)


def build_containers():
    olive = P.flat("prop_olive", (0.2, 0.23, 0.15), 0.55)
    olive_dark = P.flat("prop_olive_dark", (0.12, 0.14, 0.1), 0.5)
    stencil = P.flat("prop_stencil", (0.6, 0.58, 0.45), 0.7)
    chest("footlocker", (0.8, 0.3, 0.42), 0.06, olive, olive, olive_dark)
    with P.part("footlocker_body_"):
        P.box(-0.22, 0.22, 0.12, 0.2, 0.21, 0.212, stencil, "stencil")

    red = P.flat("prop_red", (0.45, 0.1, 0.08), 0.45)
    steel = P.flat("prop_steel", (0.3, 0.31, 0.32), 0.4)
    chest("toolbox", (0.52, 0.17, 0.22), 0.05, red, red, steel, wall=0.012, handles=False, latches=2)
    with P.part("toolbox_lid_"):
        P.box(-0.1, 0.1, 0.05, 0.085, 0.1, 0.12, steel, "handle")

    enamel = P.flat("prop_enamel", (0.74, 0.74, 0.7), 0.35)
    grey = P.flat("prop_grey", (0.4, 0.41, 0.42), 0.5)
    chest("freezer", (1.3, 0.8, 0.65), 0.07, enamel, enamel, grey, wall=0.05, handles=False, latches=0)
    with P.part("freezer_body_"):
        P.box(-0.65, 0.65, 0.0, 0.1, -0.325, 0.325, grey, "plinth")
        P.box(0.35, 0.6, 0.12, 0.3, 0.325, 0.328, grey, "grille")
    with P.part("freezer_lid_"):
        P.box(-0.25, 0.25, 0.02, 0.05, 0.654, 0.68, grey, "handle")

    card = P.flat("prop_card", (0.5, 0.39, 0.26), 0.9)
    tape = P.flat("prop_tape", (0.62, 0.55, 0.4), 0.6)
    chest("carton", (0.5, 0.34, 0.4), 0.012, card, card, tape, wall=0.008, handles=False, latches=0)
    with P.part("carton_lid_"):
        P.box(-0.25, 0.25, 0.012, 0.014, 0.17, 0.23, tape, "tape")


def build_loot():
    brown = P.flat("loot_brown", (0.24, 0.13, 0.08), 0.5)
    foil = P.flat("loot_foil", (0.62, 0.62, 0.6), 0.25)
    red = P.flat("loot_red", (0.55, 0.1, 0.1), 0.5)
    with P.part("chocolate_"):
        P.box(-0.075, 0.075, 0.0, 0.012, -0.032, 0.032, brown)
        P.box(-0.03, 0.078, 0.0, 0.0125, -0.0325, 0.0325, red, "sleeve")
        P.box(-0.078, -0.06, 0.001, 0.011, -0.03, 0.03, foil, "foil")

    green = P.flat("loot_glass", (0.18, 0.3, 0.16), 0.15)
    yellow = P.flat("loot_label", (0.7, 0.6, 0.2), 0.6)
    cap = P.flat("loot_cap", (0.5, 0.48, 0.42), 0.3)
    with P.part("soda_"):
        P.cyl((0.0, 0.0, 0.0), 0.032, 0.15, green, 10)
        P.cyl((0.0, 0.15, 0.0), 0.032, 0.06, green, 10, top_radius=0.013)
        P.cyl((0.0, 0.21, 0.0), 0.013, 0.035, green, 10)
        P.cyl((0.0, 0.245, 0.0), 0.015, 0.008, cap, 10)
        P.cyl((0.0, 0.05, 0.0), 0.0328, 0.07, yellow, 10, caps=False, name="label")

    card = P.flat("loot_packet", (0.72, 0.64, 0.42), 0.8)
    blue = P.flat("loot_blue", (0.15, 0.25, 0.45), 0.6)
    with P.part("crackers_"):
        P.box(-0.09, 0.09, 0.0, 0.05, -0.06, 0.06, card)
        P.box(-0.091, 0.091, 0.0, 0.051, -0.02, 0.02, blue, "band")

    white = P.flat("loot_white", (0.78, 0.78, 0.74), 0.4)
    with P.part("milk_"):
        P.cyl((0.0, 0.0, 0.0), 0.037, 0.08, blue, 12)
        P.cyl((0.0, 0.02, 0.0), 0.0375, 0.04, white, 12, caps=False, name="label")
        P.cyl((0.0, 0.08, 0.0), 0.036, 0.002, foil, 12, name="top")


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    build_containers()
    build_loot()
    P.finish()


if __name__ == "__build__":
    build()
