"""Builds the Makarov PM pistol held in first person, for export_model.py to
export (see the "pm" entry in assets.json).

Made from code, part by part, to the real pistol's dimensions and textured
by baking, as the rifle is (build_rifle.py, whose helpers it uses): blued
steel worn bright on its edges and a red-brown bakelite grip with its star.

Laid out in game coordinates in metres: y up, the barrel pointing along -Z,
the right-hand side +X. The origin is the top of the rear sight's notch, and
the tip of the front sight's blade sits on the same line 0.13 m ahead, so
holding the origin in front of the eye with no rotation is aiming down the
sights.

Real dimensions: 161 mm long, 127 mm high, 30.5 mm across the grip, 93.5 mm
barrel, 130 mm sight radius, eight 9x18 mm rounds in the magazine.

Four models come out of it, all in the pistol's own frame:
  pm              the frame with the barrel and its recoil spring, the
                  trigger and its guard, the hammer, the slide stop and the
                  grip ("pmf_*", baked as "pm_frame")
  pm_slide        the slide with its sights, serrations, ejection port,
                  extractor and the safety lever (which sits on the slide of
                  a real PM): it slides straight back along +Z by
                  SLIDE_TRAVEL ("pms_*", baked as "pm_slide")
  pm_magazine     the magazine seated in the grip: it is drawn out downwards
                  along the grip (GRIP_DOWN) ("pmm_*", baked as "pm_magazine")
  pm_optic_rail   a short rail dovetailed onto the top of the slide in front
                  of the rear sight, drawn only when a sight is fitted; it
                  rides on the slide ("pmr_*", baked as "pm_optic_rail")

Runs inside Blender. Set BAKE = False to keep the procedural materials.
"""

import importlib.util
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

BAKE = globals().get("BAKE", True)

BORE = -0.017          # Height of the bore axis (the sight line is y = 0)
SLIDE_TOP = -0.004     # The slide's top rib
SLIDE_BOTTOM = -0.030  # Where the slide rides on the frame
SLIDE_FRONT = -0.1435
SLIDE_REAR = 0.016
SLIDE_HALF = 0.011     # Half the slide's width
FRONT_SIGHT = -0.130   # 130 mm sight radius
MUZZLE = -0.1445
BREECH = -0.050        # Back of the barrel (93.5 mm)
CHAMBER = -0.074       # Where the barrel thickens round the chamber
SLIDE_TRAVEL = 0.040
FRAME_HALF = 0.0105
GRIP_HALF = 0.01525    # 30.5 mm across the grip
# Down the grip (the way the magazine comes out): raked back about 18 degrees.
GRIP_DOWN = Vector((0.0, -0.075, 0.025)).normalized()
GRIP_BACK = Vector((0.0, GRIP_DOWN.z, -GRIP_DOWN.y))  # Across the grip, towards the back strap
MAGAZINE_CENTRE = Vector((0.0, -0.0732, 0.0062))
MAGAZINE_HALF = (0.0072, 0.0422, 0.0138)   # Across, along the grip, front to back
RAIL_TOP = 0.0035
RAIL_Z = (-0.050, -0.006)

ATLASES = {"pm_frame": 2048, "pm_slide": 1024, "pm_magazine": 512, "pm_optic_rail": 512}


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()
rifle.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
rifle.BAKE = BAKE


def multi_box(name, boxes, mat):
    """Several boxes (x0, x1, y0, y1, z0, z1) as one object: a cutter for many grooves at once."""
    bm = bmesh.new()
    for x0, x1, y0, y1, z0, z1 in boxes:
        corners = [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]
        v = [bm.verts.new(rifle.to_blender(c)) for c in corners]
        for face in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            bm.faces.new([v[i] for i in face])
    return rifle.link(name, bm, [mat])


def bakelite_material():
    """The PM's one-piece grip: red-brown bakelite, moulded with fine
    checkering on its sides, polished by the hand where it is held, grime
    in the grooves."""
    mat, g = rifle.new_material("bakelite")
    swirl = g.remap(g.noise(35.0, 4.0), 0.3, 0.7)
    colour = g.mix_color(swirl, (0.150, 0.036, 0.016), (0.085, 0.022, 0.012))
    xyz = g.node("ShaderNodeSeparateXYZ", {"Vector": g.coordinates()})
    along, up = xyz.outputs["Y"], xyz.outputs["Z"]
    pitch = math.pi / 0.0013
    a = g.math("ABSOLUTE", g.math("SINE", g.math("MULTIPLY", g.math("ADD", along, up), pitch)))
    b = g.math("ABSOLUTE", g.math("SINE", g.math("MULTIPLY", g.math("SUBTRACT", along, up), pitch)))
    checker = g.math("MINIMUM", a, b)
    normal_x = g.node("ShaderNodeSeparateXYZ", {"Vector": g.node("ShaderNodeNewGeometry").outputs["Normal"]}).outputs["X"]
    sides = g.remap(g.math("ABSOLUTE", normal_x), 0.93, 0.99)
    worn = g.math("MULTIPLY", g.edges(0.0015, 8.0), g.remap(g.noise(60.0, 3.0), 0.35, 0.7), clamp=True)
    colour = g.mix_color(g.math("MULTIPLY", worn, 0.45), colour, (0.24, 0.085, 0.045))
    grime = g.remap(g.crevices(0.004), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.7), colour, (0.02, 0.012, 0.008))
    grooves = g.math("MULTIPLY", g.math("SUBTRACT", 1.0, checker), sides)
    colour = g.mix_color(g.math("MULTIPLY", grooves, 0.35), colour, (0.03, 0.012, 0.008))
    roughness = g.mix_float(sides, 0.38, 0.55)
    roughness = g.mix_float(worn, roughness, 0.3)
    normal = g.node("ShaderNodeBevel", {"Radius": 0.0006}, samples=8).outputs["Normal"]
    normal = g.node("ShaderNodeBump", {"Height": g.math("MULTIPLY", checker, sides), "Strength": 0.9, "Distance": 0.0004,
                                       "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, 0.0, normal)
    return mat


# ================================================================== the slide

def build_slide(blued, bright):
    h = SLIDE_HALF
    # Flat sides, the top rounded in to a narrow sighting rib.
    half = [(h, SLIDE_BOTTOM), (h, -0.0135), (0.0102, -0.0098), (0.0086, -0.0070), (0.0062, -0.0050), (0.0036, SLIDE_TOP)]
    outline = half + [(-x, y) for x, y in reversed(half)]
    slide = rifle.prism("pms_body", outline, "xy", SLIDE_FRONT, SLIDE_REAR, blued)

    cutters = []
    # Hollow round the barrel and its spring; the barrel comes out through the front.
    cutters.append(rifle.lathe("cutter_cavity", [(-0.136, 0.0), (-0.136, 0.0088), (BREECH + 0.002, 0.0088), (BREECH + 0.002, 0.0)],
                               [blued], origin=(0.0, BORE, 0.0), segments=32))
    cutters.append(rifle.lathe("cutter_muzzle", [(-0.150, 0.0), (-0.150, 0.0066), (-0.130, 0.0066), (-0.130, 0.0)],
                               [blued], origin=(0.0, BORE, 0.0), segments=32))
    # The ejection port: the right-hand side and over the top.
    cutters.append(rifle.box("cutter_port", 0.0005, 0.02, -0.0185, 0.004, -0.073, -0.047, blued))
    # The front of the slide sweeps up to the muzzle underneath.
    cutters.append(rifle.prism("cutter_nose", [(-0.16, -0.04), (-0.16, -0.0262), (SLIDE_FRONT, -0.0262), (-0.126, -0.0296),
                                               (-0.118, SLIDE_BOTTOM - 0.0002), (-0.118, -0.04)], "zy", -0.03, 0.03, blued))
    # Where the hammer strikes, at the back.
    cutters.append(rifle.box("cutter_hammer", -0.0044, 0.0044, -0.04, -0.0105, 0.0085, 0.03, blued))
    # Gripping grooves on both sides at the back.
    grooves = []
    for k in range(8):
        z = -0.0045 + k * 0.0024
        for side in (-1.0, 1.0):
            x0, x1 = sorted((side * (h - 0.0008), side * 0.02))
            grooves.append((x0, x1, -0.0285, -0.0125, z, z + 0.0011))
    cutters += [rifle.box(f"cutter_groove_{k}", *groove, blued) for k, groove in enumerate(grooves)]
    # The anti-glare waves along the top rib.
    waves = [(-0.0037, 0.0037, SLIDE_TOP - 0.00035, 0.01, -0.124 + k * 0.0022, -0.124 + k * 0.0022 + 0.0008) for k in range(52)]
    cutters += [rifle.box(f"cutter_wave_{k}", *wave, blued) for k, wave in enumerate(waves)]
    rifle.cut(slide, *cutters)
    parts = [slide]

    # Rear sight: a block dovetailed across the slide, its notch at the origin.
    sight = rifle.prism("pms_rear_sight", [(-0.0062, SLIDE_TOP - 0.001), (-0.0058, -0.0006), (-0.0052, 0.0), (0.0052, 0.0),
                                           (0.0058, -0.0006), (0.0062, SLIDE_TOP - 0.001)], "xy", -0.0025, 0.0055, blued)
    rifle.cut(sight, rifle.box("cutter_notch", -0.0011, 0.0011, -0.0022, 0.002, -0.01, 0.01, blued))
    parts.append(rifle.bevel(sight, 0.0002, 1))
    # Front sight: a half-moon blade, part of the slide.
    parts.append(rifle.prism("pms_front_sight", [(-0.1365, SLIDE_TOP - 0.0005), (-0.1345, -0.0016), (-0.1322, -0.0003), (FRONT_SIGHT, 0.0),
                                                 (-0.1262, 0.0), (-0.1262, SLIDE_TOP - 0.0005)], "zy", -0.0009, 0.0009, blued))
    # Extractor: a bar let into the right-hand side behind the port.
    parts.append(rifle.box("pms_extractor", h - 0.0006, h + 0.0005, -0.0188, -0.0152, -0.047, -0.016, blued, 0.0003))
    # Safety: on the left at the back, its lever pointing forward (safe is up).
    pivot = (-h, -0.0125, 0.0065)
    parts.append(rifle.lathe("pms_safety_hub", [(0.0, 0.0), (0.0, 0.0042), (0.0022, 0.0042), (0.0026, 0.0036), (0.0026, 0.0)], [blued],
                             origin=pivot, axis=(-1.0, 0.0, 0.0), segments=24))
    lever = rifle.prism("pms_safety_lever", rifle.rounded([(0.0065, -0.0105), (0.0065, -0.0150), (-0.0085, -0.0165), (-0.0125, -0.0158),
                                                           (-0.0125, -0.0122), (-0.0085, -0.0128)], 0.0007, 3),
                        "zy", -h - 0.0030, -h - 0.0002, blued)
    parts.append(rifle.bevel(lever, 0.0003, 1))
    parts.append(rifle.box("pms_safety_pad", -h - 0.0046, -h - 0.0028, -0.0166, -0.0122, -0.0125, -0.0085, blued, 0.0004))
    # The firing pin's end in the breech face is hidden; its retaining plate shows at the back.
    return parts


# ================================================================== the frame

def build_frame(blued, bright, bakelite, bore):
    parts = []
    f = FRAME_HALF
    # Side view of the frame: the rails under the slide, the tang, the back
    # strap down to the heel, the butt, the front strap, and under the slide
    # forward to where the trigger guard hinges.
    outline = [(-0.1175, SLIDE_BOTTOM), (0.0185, SLIDE_BOTTOM), (0.0225, -0.0325), (0.0235, -0.0370), (0.0215, -0.0450),
               (0.0428, -0.1040), (0.0421, -0.1058), (-0.0020, -0.1205), (-0.0270, -0.0460), (-0.0300, -0.0405),
               (-0.0900, -0.0405), (-0.1120, -0.0370), (-0.1175, -0.0335)]
    frame = rifle.prism("pmf_frame", rifle.rounded(outline, [0.0, 0.001, 0.002, 0.003, 0.004, 0.0, 0.002, 0.003, 0.004, 0.003, 0.004, 0.003, 0.002], 4),
                        "zy", -f, f, blued)
    # The magazine well, open at the butt.
    well = rifle.oriented_box("cutter_well", MAGAZINE_CENTRE + GRIP_DOWN * 0.012, [(1, 0, 0), GRIP_DOWN, GRIP_BACK],
                              (MAGAZINE_HALF[0] + 0.0005, MAGAZINE_HALF[1] + 0.012, MAGAZINE_HALF[2] + 0.0005), blued)
    # The trigger's slot in the underside.
    slot = rifle.box("cutter_trigger", -0.0032, 0.0032, -0.046, -0.036, -0.062, -0.044, blued)
    # Clearance for the hammer between the rails at the back.
    hammer_slot = rifle.box("cutter_hammer", -0.0042, 0.0042, -0.036, -0.02, 0.0095, 0.03, blued)
    rifle.cut(frame, well, slot, hammer_slot)
    parts.append(rifle.bevel(frame, 0.0006, 2, angle=40.0))

    # Barrel, pinned to the frame: the slide runs back over it.
    parts.append(rifle.lathe("pmf_barrel", [(-0.110, 0.0), (-0.110, 0.0046), (MUZZLE + 0.0008, 0.0046), (MUZZLE, 0.0052), (MUZZLE, 0.0058),
                                            (MUZZLE + 0.0006, 0.00625), (CHAMBER, 0.00625), (CHAMBER + 0.0012, 0.0084), (BREECH, 0.0084), (BREECH, 0.0)],
                             [blued, bore], origin=(0.0, BORE, 0.0), segments=32, segment_mats=[1, 1, 0, 0, 0, 0, 0, 0, 0]))
    # Its recoil spring, wound round it inside the slide.
    spring = []
    z = -0.0945
    while z < CHAMBER - 0.002:
        spring += [(z, 0.0069), (z + 0.0004, 0.0083), (z + 0.0011, 0.0083), (z + 0.0015, 0.0069)]
        z += 0.0022
    parts.append(rifle.lathe("pmf_spring", [(-0.0945, 0.0)] + spring + [(spring[-1][0], 0.0)], [bright], origin=(0.0, BORE, 0.0),
                             segments=20))
    # The barrel's seat in the frame, and the feed ramp under the chamber.
    parts.append(rifle.box("pmf_barrel_seat", -0.0078, 0.0078, SLIDE_BOTTOM - 0.001, BORE - 0.003, -0.066, BREECH + 0.004, blued, 0.0005))

    # Trigger guard: a loop hinged at the front (it is pulled down to strip the pistol).
    path = rifle.smooth_path([(0.0, -0.0385, -0.0920), (0.0, -0.0490, -0.0905), (0.0, -0.0590, -0.0830), (0.0, -0.0640, -0.0700),
                              (0.0, -0.0645, -0.0500), (0.0, -0.0628, -0.0340), (0.0, -0.0590, -0.0235), (0.0, -0.0560, -0.0205)], 6)
    section = rifle.rounded([(-0.0017, -0.0052), (0.0017, -0.0052), (0.0017, 0.0052), (-0.0017, 0.0052)], 0.0011, 3)
    parts.append(rifle.sweep("pmf_trigger_guard", path, section, blued))
    # Trigger: a curved blade.
    path = rifle.smooth_path([(0.0, -0.0380, -0.0535), (0.0, -0.0455, -0.0550), (0.0, -0.0530, -0.0540), (0.0, -0.0590, -0.0505),
                              (0.0, -0.0615, -0.0480)], 5)
    section = rifle.rounded([(-0.0014, -0.0029), (0.0014, -0.0029), (0.0014, 0.0029), (-0.0014, 0.0029)], 0.0008, 3)
    parts.append(rifle.sweep("pmf_trigger", path, section, blued, scales=[1.0] * (len(path) - 3) + [0.9, 0.75, 0.55]))

    # Hammer, down: its spur stands behind the slide.
    hammer = rifle.prism("pmf_hammer", rifle.rounded([(0.0105, -0.0350), (0.0110, -0.0200), (0.0150, -0.0128), (0.0222, -0.0112),
                                                      (0.0262, -0.0128), (0.0268, -0.0158), (0.0240, -0.0180), (0.0205, -0.0188),
                                                      (0.0190, -0.0350)], 0.0012, 3), "zy", -0.0038, 0.0038, blued)
    grooves = [(-0.01, 0.01, -0.0113 - 0.0006, 0.0, 0.0160 + k * 0.0016, 0.0160 + k * 0.0016 + 0.0007) for k in range(6)]
    rifle.cut(hammer, multi_box("cutter_hammer_grooves", grooves, blued))
    parts.append(rifle.bevel(hammer, 0.0003, 1))

    # Slide stop: a lever along the left of the frame over the trigger, with a thumb shelf.
    stop = rifle.prism("pmf_slide_stop", rifle.rounded([(-0.0560, -0.0310), (-0.0125, -0.0305), (-0.0105, -0.0325), (-0.0125, -0.0350),
                                                        (-0.0560, -0.0345)], 0.0008, 3), "zy", -f - 0.0016, -f + 0.0002, blued)
    parts.append(rifle.bevel(stop, 0.0003, 1))
    parts.append(rifle.box("pmf_slide_stop_shelf", -f - 0.0040, -f - 0.0012, -0.0332, -0.0304, -0.0235, -0.0125, blued, 0.0005))
    # The magazine catch at the heel of the butt.
    parts.append(rifle.oriented_box("pmf_magazine_catch", Vector((0.0, -0.1065, 0.0440)), [(1, 0, 0), GRIP_DOWN, GRIP_BACK],
                                    (0.0050, 0.0042, 0.0022), blued))
    # Lanyard loop on the left of the butt.
    loop = rifle.smooth_path([(-f - 0.0002, -0.0960, 0.0300), (-f - 0.0050, -0.0968, 0.0303), (-f - 0.0058, -0.1010, 0.0317),
                              (-f - 0.0050, -0.1052, 0.0331), (-f - 0.0002, -0.1060, 0.0334)], 5)
    parts.append(rifle.sweep("pmf_lanyard_loop", loop, 0.0011, blued, up=(0.0, 0.0, 1.0)))

    # Grip: one piece of bakelite wrapped round the back strap, held by a screw at the back.
    g = GRIP_HALF
    panel = rifle.prism("pmf_grip", rifle.rounded([(-0.0205, -0.0475), (0.0195, -0.0440), (0.0250, -0.0460), (0.0452, -0.1030),
                                                   (0.0440, -0.1052), (0.0030, -0.1189), (-0.0010, -0.1165)],
                                                  [0.004, 0.004, 0.003, 0.003, 0.002, 0.002, 0.003], 4), "zy", -g, g, bakelite)
    panel = rifle.bevel(panel, 0.0034, 4, angle=40.0)
    parts.append(panel)
    # The star in its ring, moulded on both sides.
    centre = Vector((0.0, -0.0760, 0.0135))
    for side in (-1.0, 1.0):
        low, high = sorted((side * (g - 0.0002), side * (g + 0.0005)))
        def star_point(k):
            radius = 0.0062 if k % 2 == 0 else 0.0025
            angle = math.pi / 2 + k * math.pi / 5
            return (centre.z + radius * math.cos(angle), centre.y + radius * math.sin(angle))
        for k in range(0, 10, 2):  # Five kites: a concave outline does not fill reliably
            kite = [(centre.z, centre.y), star_point(k - 1), star_point(k), star_point(k + 1)]
            parts.append(rifle.prism(f"pmf_star_{'l' if side < 0 else 'r'}_{k}", kite, "zy", low, high, bakelite))
        parts.append(rifle.ring_prism(f"pmf_star_ring_{'l' if side < 0 else 'r'}", rifle.circle(centre.z, centre.y, 0.0086, 32),
                                      rifle.circle(centre.z, centre.y, 0.0074, 32), "zy", low, high, bakelite))
    # The grip screw, in the back.
    back = Vector((0.0, -0.0800, 0.0362))
    parts.append(rifle.lathe("pmf_grip_screw", [(0.0, 0.0), (0.0, 0.0030), (0.0010, 0.0030), (0.0014, 0.0024), (0.0014, 0.0)], [blued],
                             origin=back + GRIP_BACK * 0.0008, axis=tuple(GRIP_BACK), segments=20))
    return parts


# ================================================================== the magazine

def build_magazine(bright, blued):
    parts = []
    body = rifle.oriented_box("pmm_body", MAGAZINE_CENTRE, [(1, 0, 0), GRIP_DOWN, GRIP_BACK], MAGAZINE_HALF, bright)
    # The long window in each side through which the rounds are counted (here: a shallow recess).
    window = []
    for side in (-1.0, 1.0):
        window.append(rifle.oriented_box("cutter_window", MAGAZINE_CENTRE + Vector((side * MAGAZINE_HALF[0], 0.0, 0.0)) + GRIP_DOWN * 0.004,
                                         [(1, 0, 0), GRIP_DOWN, GRIP_BACK], (0.0007, 0.030, 0.0050), bright))
    rifle.cut(body, *window)
    parts.append(rifle.bevel(body, 0.0008, 2))
    # Floor plate, with its lip under the little finger at the front.
    bottom = MAGAZINE_CENTRE + GRIP_DOWN * MAGAZINE_HALF[1]
    plate = rifle.oriented_box("pmm_floor_plate", bottom + GRIP_DOWN * 0.0016 - GRIP_BACK * 0.0020, [(1, 0, 0), GRIP_DOWN, GRIP_BACK],
                               (0.0098, 0.0016, 0.0200), blued)
    parts.append(rifle.bevel(plate, 0.0007, 2))
    # The top round under the feed lips (seen through the ejection port with the slide back).
    top = MAGAZINE_CENTRE - GRIP_DOWN * (MAGAZINE_HALF[1] - 0.0045)
    return parts


# ================================================================== the optic rail

def build_rail(blued):
    z0, z1 = RAIL_Z
    half = [(0.0040, SLIDE_TOP - 0.0012), (0.0105, SLIDE_TOP + 0.0030), (0.0105, SLIDE_TOP + 0.0050), (0.0080, RAIL_TOP), ]
    outline = half + [(-x, y) for x, y in reversed(half)]
    rail = rifle.prism("pmr_rail", outline, "xy", z0, z1, blued)
    slots = [(-0.02, 0.02, RAIL_TOP - 0.0022, 0.02, z0 + 0.006 + k * 0.010, z0 + 0.006 + k * 0.010 + 0.0052) for k in range(4)]
    rifle.cut(rail, multi_box("cutter_rail_slots", slots, blued))
    parts = [rifle.bevel(rail, 0.0003, 1)]
    # Two cross screws clamp it to the slide.
    for z in (z0 + 0.0035, z1 - 0.0035):
        parts.append(rifle.lathe(f"pmr_screw_{len(parts)}", [(0.0, 0.0), (0.0, 0.0016), (0.0008, 0.0016), (0.0010, 0.0012), (0.0010, 0.0)],
                                 [blued], origin=(0.0, RAIL_TOP - 0.0001, z), axis=(0.0, 1.0, 0.0), segments=16))
    return parts


def build():
    rifle.clear_scene()
    blued = rifle.steel_material("blued_steel", (0.040, 0.043, 0.052), (0.050, 0.044, 0.046), 0.48, 1.0, 0.0002)
    bright = rifle.steel_material("magazine_steel", (0.30, 0.30, 0.31), (0.22, 0.22, 0.23), 0.42, 0.3, 0.0002)
    bakelite = bakelite_material()
    bore = rifle.bore_material()

    slide = build_slide(blued, bright)
    frame = build_frame(blued, bright, bakelite, bore)
    magazine = build_magazine(bright, blued)
    rail = build_rail(blued)
    if BAKE:
        rifle.ATLASES.update(ATLASES)
        rifle.bake({"pm_frame": frame, "pm_slide": slide, "pm_magazine": magazine, "pm_optic_rail": rail})


# export_model.py runs this script as __build__.
if __name__ == "__build__":
    build()
