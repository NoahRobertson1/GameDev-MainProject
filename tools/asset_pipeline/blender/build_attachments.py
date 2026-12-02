"""Builds what can be fitted to the firearms, for export_model.py to export
(the "attachments" entry in assets.json). Made from code and textured by
baking, as the rifle is (build_rifle.py, whose helpers it uses): black
anodised aluminium and parkerised steel, worn pale on the edges.

Game coordinates in metres, y up, -Z ahead, each model in its own frame:

  red_dot           a small tube reflex sight (Aimpoint Micro pattern) on a
                    low clamp. Origin: the centre of the underside of its
                    clamp. The tube is open (no lenses): the player looks
                    through it, and the game draws the dot. Its optical axis
                    is RED_DOT_AXIS above the origin ("reddot_*").
  scope_4x          a 4x telescopic sight (26 mm tube, 38 mm objective,
                    290 mm long) in two rings on a clamp base. Origin: the
                    centre of the underside of the base; optical axis
                    SCOPE_AXIS above it. The body is "scope_body" and its
                    two lenses "scope_glass" (their own dark glass material).
  suppressor        a 190 mm sound suppressor, 38 mm across, with a collar
                    that goes over the muzzle. Origin: the centre of its
                    rear face; its body runs along -Z ("suppressor_*").
  k98k_optic_rail   in the Karabiner 98k's own frame (origin: its rear
                    sight): a rail over the action on two saddles, one on
                    the receiver ring and one on the bridge, ending in front
                    of the bolt handle. Drawn only when a sight is fitted;
                    centred over the bore ("k98krail_*").

Runs inside Blender. Set BAKE = False to keep the procedural materials.
"""

import importlib.util
import math
from pathlib import Path

import bpy
from mathutils import Vector

BAKE = globals().get("BAKE", True)

RED_DOT_AXIS = 0.032     # Height of the red dot's optical axis above the underside of its clamp
RED_DOT_HALF = 0.031     # Half its tube's length
RED_DOT_OUTER = 0.0165
RED_DOT_INNER = 0.0115   # The window's radius

SCOPE_AXIS = 0.036
SCOPE_FRONT = -0.145     # The objective's rim
SCOPE_BACK = 0.145       # The eyepiece's rim
SCOPE_TUBE = 0.013
SCOPE_OBJECTIVE = 0.019
SCOPE_EYEPIECE = 0.0185
SCOPE_OBJECTIVE_LENS = 0.0165
SCOPE_EYEPIECE_LENS = 0.0150

SUPPRESSOR_LENGTH = 0.190
SUPPRESSOR_RADIUS = 0.019

# The Karabiner 98k's own layout (build_rifle.py).
K98K_BORE = -0.032
K98K_RING = (0.0545, 0.1070, 0.0179)     # Receiver ring: from, to, radius
K98K_BRIDGE = (0.1920, 0.2280, 0.0170)   # Receiver bridge
K98K_RAIL_Z = (0.050, 0.212)             # The bolt handle's root turns up at z = 0.216
K98K_RAIL_TOP = 0.002
K98K_RAIL_HALF = 0.0105

ATLASES = {"red_dot": 1024, "scope_body": 1024, "suppressor": 1024, "optic_rail_k98k": 1024}


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()
rifle.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
rifle.BAKE = BAKE


def glass_material():
    """Coated lens glass: nearly black, with a blue-violet sheen. Not baked: plain values."""
    mat = bpy.data.materials.new("scope_glass")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (0.012, 0.016, 0.035, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.06
    bsdf.inputs["Metallic"].default_value = 0.0
    mat["game_ready"] = 1
    return mat


def rail_profile(top, half, depth=0.0058):
    """The cross-section of a sight rail: flat on top, bevelled to a dovetail each side."""
    side = [(half - 0.0028, top - depth), (half, top - depth + 0.0028), (half, top - 0.0022), (half - 0.0022, top)]
    return side + [(-x, y) for x, y in reversed(side)]


def rail(name, z0, z1, top, half, mat):
    body = rifle.prism(name, rail_profile(top, half), "xy", z0, z1, mat)
    cutters = []
    z = z0 + 0.0045
    k = 0
    while z + 0.0052 < z1 - 0.003:
        cutters.append(rifle.box(f"cutter_slot_{k}", -0.03, 0.03, top - 0.0026, top + 0.01, z, z + 0.0052, mat))
        z += 0.0100
        k += 1
    rifle.cut(body, *cutters)
    return body


def clamp(prefix, z0, z1, mat, knob_z=None):
    """A clamp base that sits on a rail: its body (underside at y = 0), a jaw on the left and a cross bolt with a knob on the right."""
    parts = [rifle.box(f"{prefix}_base", -0.0125, 0.0125, 0.0, 0.0085, z0, z1, mat, 0.0008)]
    parts.append(rifle.box(f"{prefix}_jaw", -0.0150, -0.0118, -0.0048, 0.0070, z0 + 0.003, z1 - 0.003, mat, 0.0006))
    parts.append(rifle.box(f"{prefix}_jaw_fixed", 0.0118, 0.0142, -0.0048, 0.0070, z0 + 0.003, z1 - 0.003, mat, 0.0006))
    for index, z in enumerate(knob_z or [(z0 + z1) * 0.5]):
        parts.append(rifle.lathe(f"{prefix}_knob_{index}", [(0.0, 0.0), (0.0, 0.0034), (0.0030, 0.0034), (0.0030, 0.0062), (0.0085, 0.0062),
                                                           (0.0095, 0.0052), (0.0095, 0.0)], [mat], origin=(-0.0150, 0.0012, z),
                                 axis=(-1.0, 0.0, 0.0), segments=12))
    return parts


# ================================================================== red dot

def build_red_dot(black):
    y = RED_DOT_AXIS
    h, ro, ri = RED_DOT_HALF, RED_DOT_OUTER, RED_DOT_INNER
    parts = clamp("reddot", -0.020, 0.020, black)
    # The tube: open right through, its ends bevelled into shallow hoods.
    tube = [(-h, ri), (-h, ro - 0.0012), (-h + 0.0015, ro), (h - 0.0015, ro), (h, ro - 0.0012), (h, ri), (-h, ri)]
    parts.append(rifle.lathe("reddot_tube", tube, [black], origin=(0.0, y, 0.0), segments=40))
    # The housing under and beside the tube.
    parts.append(rifle.box("reddot_housing", -0.0135, 0.0135, 0.0080, y - ri - 0.0012, -0.0235, 0.0235, black, 0.0012))
    for side in (-1.0, 1.0):
        x0, x1 = sorted((side * 0.0118, side * 0.0160))
        parts.append(rifle.box(f"reddot_cheek_{side:+.0f}", x0, x1, 0.0120, y + 0.0040, -0.0200, 0.0200, black, 0.0012))
    # Elevation turret on top, the brightness dial (and battery) on the right.
    parts.append(rifle.lathe("reddot_turret", [(0.0, 0.0), (0.0, 0.0062), (0.0052, 0.0062), (0.0060, 0.0054), (0.0060, 0.0)], [black],
                             origin=(0.0, y + ro - 0.0008, 0.0060), axis=(0.0, 1.0, 0.0), segments=20))
    parts.append(rifle.lathe("reddot_dial", [(0.0, 0.0), (0.0, 0.0098), (0.0050, 0.0098), (0.0050, 0.0108), (0.0098, 0.0108),
                                            (0.0108, 0.0096), (0.0108, 0.0)], [black],
                             origin=(0.0150, y - 0.0010, 0.0040), axis=(1.0, 0.0, 0.0), segments=20))
    parts.append(rifle.lathe("reddot_windage", [(0.0, 0.0), (0.0, 0.0050), (0.0030, 0.0050), (0.0036, 0.0044), (0.0036, 0.0)], [black],
                             origin=(-0.0158, y, -0.0080), axis=(-1.0, 0.0, 0.0), segments=16))
    return parts


# ================================================================== 4x scope

def build_scope(black, glass):
    y = SCOPE_AXIS
    f, b = SCOPE_FRONT, SCOPE_BACK
    parts = clamp("scope", -0.062, 0.062, black, knob_z=[-0.040, 0.040])
    profile = [(f + 0.0060, SCOPE_OBJECTIVE_LENS), (f, SCOPE_OBJECTIVE_LENS), (f, SCOPE_OBJECTIVE - 0.0008), (f + 0.0012, SCOPE_OBJECTIVE),
               (f + 0.0480, SCOPE_OBJECTIVE), (f + 0.0700, SCOPE_TUBE), (b - 0.0780, SCOPE_TUBE), (b - 0.0580, SCOPE_EYEPIECE - 0.0012),
               (b - 0.0200, SCOPE_EYEPIECE - 0.0012), (b - 0.0190, SCOPE_EYEPIECE), (b - 0.0010, SCOPE_EYEPIECE),
               (b, SCOPE_EYEPIECE - 0.0010), (b, SCOPE_EYEPIECE_LENS), (b - 0.0050, SCOPE_EYEPIECE_LENS)]
    parts.append(rifle.lathe("scope_tube", profile, [black], origin=(0.0, y, 0.0), segments=40))
    # The adjustment saddle with its elevation (top) and windage (right) turrets.
    parts.append(rifle.box("scope_saddle", -0.0150, 0.0150, y - 0.0150, y + 0.0150, -0.0130, 0.0130, black, 0.0025, 3))
    turret = [(0.0, 0.0), (0.0, 0.0090), (0.0050, 0.0090), (0.0050, 0.0102), (0.0135, 0.0102), (0.0150, 0.0088), (0.0150, 0.0)]
    parts.append(rifle.lathe("scope_turret_top", turret, [black], origin=(0.0, y + 0.0145, 0.0), axis=(0.0, 1.0, 0.0), segments=24))
    parts.append(rifle.lathe("scope_turret_side", turret, [black], origin=(0.0145, y, 0.0), axis=(1.0, 0.0, 0.0), segments=24))
    # Two rings on pedestals.
    for index, z in enumerate((-0.040, 0.040)):
        ring = [(z - 0.0070, SCOPE_TUBE - 0.0003), (z - 0.0070, SCOPE_TUBE + 0.0030), (z - 0.0060, SCOPE_TUBE + 0.0040),
                (z + 0.0060, SCOPE_TUBE + 0.0040), (z + 0.0070, SCOPE_TUBE + 0.0030), (z + 0.0070, SCOPE_TUBE - 0.0003),
                (z - 0.0070, SCOPE_TUBE - 0.0003)]
        parts.append(rifle.lathe(f"scope_ring_{index}", ring, [black], origin=(0.0, y, 0.0), segments=32))
        parts.append(rifle.box(f"scope_pedestal_{index}", -0.0085, 0.0085, 0.0075, y - SCOPE_TUBE + 0.0010, z - 0.0070, z + 0.0070, black, 0.0010))
        for side in (-1.0, 1.0):  # The ring's clamping lugs and their screws
            x0, x1 = sorted((side * (SCOPE_TUBE + 0.0025), side * (SCOPE_TUBE + 0.0085)))
            parts.append(rifle.box(f"scope_lug_{index}_{side:+.0f}", x0, x1, y - 0.0032, y + 0.0032, z - 0.0070, z + 0.0070, black, 0.0008))
            parts.append(rifle.lathe(f"scope_screw_{index}_{side:+.0f}", [(0.0, 0.0), (0.0, 0.0022), (0.0012, 0.0022), (0.0016, 0.0016), (0.0016, 0.0)],
                                     [black], origin=(side * (SCOPE_TUBE + 0.0055), y + 0.0031, z), axis=(0.0, 1.0, 0.0), segments=12))
    # The lenses, set back inside their rims: their own material.
    lenses = [rifle.lathe("scope_glass_objective", [(f + 0.0058, 0.0), (f + 0.0050, SCOPE_OBJECTIVE_LENS * 0.6), (f + 0.0062, SCOPE_OBJECTIVE_LENS + 0.0004),
                                                    (f + 0.0080, SCOPE_OBJECTIVE_LENS + 0.0004), (f + 0.0080, 0.0)],
                          [glass], origin=(0.0, y, 0.0), segments=32),
              rifle.lathe("scope_glass_eyepiece", [(b - 0.0070, 0.0), (b - 0.0070, SCOPE_EYEPIECE_LENS + 0.0004),
                                                   (b - 0.0052, SCOPE_EYEPIECE_LENS + 0.0004), (b - 0.0044, SCOPE_EYEPIECE_LENS * 0.6), (b - 0.0040, 0.0)],
                          [glass], origin=(0.0, y, 0.0), segments=32)]
    return parts, lenses


# ================================================================== suppressor

def build_suppressor(parkerised, bore):
    length, r = SUPPRESSOR_LENGTH, SUPPRESSOR_RADIUS
    profile = [(0.0, 0.0), (0.0, 0.0118), (-0.0006, 0.0124), (-0.0170, 0.0124), (-0.0170, r - 0.0030), (-0.0200, r)]
    # Knurled bands behind the middle, where it is gripped to screw it on.
    for z in (-0.030, -0.036, -0.042):
        profile += [(z, r), (z - 0.0008, r - 0.0009), (z - 0.0026, r - 0.0009), (z - 0.0034, r)]
    profile += [(-length + 0.0260, r), (-length + 0.0252, r - 0.0008), (-length + 0.0236, r - 0.0008), (-length + 0.0228, r),
                (-length + 0.0030, r), (-length, r - 0.0030), (-length, 0.0058), (-length + 0.0020, 0.0052)]
    outside = len(profile) - 1
    profile += [(-length + 0.0300, 0.0052), (-length + 0.0300, 0.0)]
    mats = [0] * outside + [1, 1]
    body = rifle.lathe("suppressor_body", profile, [parkerised, bore], origin=(0.0, 0.0, 0.0), segments=40, segment_mats=mats)
    return [body]


# ================================================================== the rifle's rail

def build_k98k_rail(black):
    z0, z1 = K98K_RAIL_Z
    top = K98K_RAIL_TOP
    parts = [rail("k98krail_rail", z0, z1, top, K98K_RAIL_HALF, black)]
    # Saddles on the receiver ring and the bridge, shaped to them and screwed down.
    for index, (from_z, to_z, radius, a, b) in enumerate(((*K98K_RING, 0.058, 0.103), (*K98K_BRIDGE, 0.1945, 0.2115))):
        saddle = rifle.prism(f"k98krail_saddle_{index}", [(-0.0128, K98K_BORE + 0.0085), (-0.0128, top - 0.0070), (-0.0090, top - 0.0048),
                                                          (0.0090, top - 0.0048), (0.0128, top - 0.0070), (0.0128, K98K_BORE + 0.0085)],
                             "xy", a, b, black)
        receiver = rifle.lathe("cutter_receiver", [(a - 0.01, 0.0), (a - 0.01, radius), (b + 0.01, radius), (b + 0.01, 0.0)], [black],
                               origin=(0.0, K98K_BORE, 0.0), segments=56)
        rifle.cut(saddle, receiver)
        parts.append(rifle.bevel(saddle, 0.0005, 2))
        for z in (a + 0.0045, b - 0.0045):
            for side in (-1.0, 1.0):
                parts.append(rifle.lathe(f"k98krail_screw_{index}_{len(parts)}", [(0.0, 0.0), (0.0, 0.0024), (0.0010, 0.0024), (0.0014, 0.0018), (0.0014, 0.0)],
                                         [black], origin=(side * 0.0126, K98K_BORE + 0.0120, z), axis=(side, 0.0, 0.0), segments=12))
    return parts


def build():
    rifle.clear_scene()
    black = rifle.steel_material("anodised", (0.018, 0.018, 0.019), (0.026, 0.025, 0.025), 0.62, 0.55, 0.0003)
    parkerised = rifle.steel_material("parkerised", (0.050, 0.052, 0.050), (0.066, 0.064, 0.058), 0.68, 0.5, 0.0003)
    bore = rifle.bore_material()
    glass = glass_material()

    red_dot = build_red_dot(black)
    scope, lenses = build_scope(black, glass)
    suppressor = build_suppressor(parkerised, bore)
    k98k_rail = build_k98k_rail(parkerised)
    if BAKE:
        rifle.ATLASES.update(ATLASES)
        # Baked one at a time, each alone: they are modelled on top of one another at the origin.
        # (A group whose name starts with "k98k" would be baked with the others in view.)
        for lens in lenses:
            lens.hide_render = True
        rifle.bake({"red_dot": red_dot, "scope_body": scope, "suppressor": suppressor, "optic_rail_k98k": k98k_rail})
        for lens in lenses:
            lens.hide_render = False


if __name__ == "__build__":
    build()
