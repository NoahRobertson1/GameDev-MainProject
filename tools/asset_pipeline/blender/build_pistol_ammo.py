"""Builds the pistol's ammunition, for export_model.py to export (the
"ammo_9x18" entry in assets.json), textured by baking as the rifle is
(build_rifle.py, whose helpers it uses):

  case_9x18       the spent 9x18 mm Makarov case the pistol throws out,
                  turned from its profile to the cartridge's dimensions:
                  18.1 mm long, 9.95 mm across the rim and base, 9.9 mm at
                  the mouth, with its extractor groove and a fired primer.
                  Laid out like the rifle's case: along the Z axis, mouth
                  towards -Z, its origin halfway along it ("case_*").
  ammo_box_9x18   a small grey-brown cardboard box of sixteen rounds with a
                  paper label, as they lie about: 54 x 40 x 27 mm, standing
                  on the ground with its origin under its middle ("box_*").

Runs inside Blender. Set BAKE = False to keep the procedural materials.
"""

import importlib.util
from pathlib import Path

BAKE = globals().get("BAKE", True)
ATLASES = {"case_9x18": 256, "box_9x18": 512}

LENGTH = 0.0181
BOX = (0.054, 0.027, 0.040)   # Across, high, deep

# (distance from the base, radius) in millimetres, as build_case.py's.
PROFILE = [
    (0.40, 0.0), (0.32, 0.40), (0.16, 0.75), (0.08, 0.95),   # Firing pin dent
    (0.08, 2.10), (0.20, 2.22),                              # Primer face and its edge
    (0.20, 2.30), (0.00, 2.42),                              # Primer pocket
    (0.00, 4.60), (0.35, 4.975), (0.95, 4.975), (1.20, 4.80),  # Base chamfer and rim
    (1.45, 4.35), (1.85, 4.35), (2.60, 4.96),                # Extractor groove
    (17.95, 4.955), (18.10, 4.85),                           # Body to the mouth
    (18.10, 4.62), (17.90, 4.58), (5.00, 4.55), (4.00, 0.0),  # Inside
]
PRIMER_SPANS = range(0, 5)
INSIDE_SPANS = range(16, len(PROFILE) - 1)


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()
rifle.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
rifle.BAKE = BAKE


def case_material():
    """Lacquered steel, as Soviet pistol cases were: red-brown lacquer worn to
    grey steel on the rim and mouth, scratched along its length, sooted at the mouth."""
    mat, g = rifle.new_material("case")
    along = g.node("ShaderNodeSeparateXYZ", {"Vector": g.coordinates()}).outputs["Y"]
    patches = g.remap(g.noise(260.0, 3.0), 0.3, 0.7)
    edges = g.math("MULTIPLY", g.edges(0.0003, 10.0), g.remap(g.noise(1200.0, 3.0), 0.3, 0.7, 0.3, 1.0), clamp=True)
    scratches = g.remap(g.noise(1.0, 3.0, g.coordinates((6000.0, 90.0, 6000.0))), 0.66, 0.8)
    colour = g.mix_color(patches, (0.20, 0.085, 0.035), (0.15, 0.065, 0.030))
    colour = g.mix_color(edges, colour, (0.42, 0.42, 0.43))
    roughness = g.mix_float(edges, g.remap(patches, 0.0, 1.0, 0.35, 0.5), 0.38)
    roughness = g.mix_float(g.math("MULTIPLY", scratches, 0.6), roughness, 0.55)
    soot = g.math("MULTIPLY", g.remap(along, 0.0045, 0.009), g.remap(g.noise(700.0, 2.0), 0.3, 0.7, 0.6, 1.0), clamp=True)
    colour = g.mix_color(g.math("MULTIPLY", soot, 0.8), colour, (0.035, 0.03, 0.026))
    roughness = g.mix_float(soot, roughness, 0.75)
    metallic = g.mix_float(soot, g.remap(edges, 0.0, 1.0, 0.35, 1.0), 0.2)
    grime = g.remap(g.crevices(0.0015), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.7), colour, (0.03, 0.022, 0.012))
    normal = g.node("ShaderNodeBevel", {"Radius": 0.00012}, samples=8).outputs["Normal"]
    normal = g.node("ShaderNodeBump", {"Height": g.math("MULTIPLY", scratches, -1.0), "Strength": 0.08, "Distance": 0.0001,
                                       "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, metallic, normal)
    return mat


def primer_material():
    mat, g = rifle.new_material("primer")
    colour = g.mix_color(g.remap(g.noise(500.0, 3.0), 0.3, 0.7), (0.70, 0.45, 0.20), (0.55, 0.33, 0.15))
    grime = g.remap(g.crevices(0.001), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.8), colour, (0.03, 0.02, 0.012))
    g.finish(colour, 0.3, 1.0, g.node("ShaderNodeBevel", {"Radius": 0.0001}, samples=8).outputs["Normal"])
    return mat


def inside_material():
    mat, g = rifle.new_material("case_inside")
    g.finish((0.03, 0.025, 0.02), 0.7, 0.0, g.node("ShaderNodeNewGeometry").outputs["Normal"])
    return mat


def cardboard_material():
    """Grey-brown pasteboard, scuffed pale at the corners and stained, with a
    paper label across the top and down the front printed with a few dark lines."""
    mat, g = rifle.new_material("cardboard")
    xyz = g.node("ShaderNodeSeparateXYZ", {"Vector": g.coordinates()})
    x, depth, up = xyz.outputs["X"], xyz.outputs["Y"], xyz.outputs["Z"]
    fibres = g.remap(g.noise(1.0, 3.0, g.coordinates((120.0, 900.0, 900.0))), 0.3, 0.7)
    colour = g.mix_color(fibres, (0.19, 0.155, 0.110), (0.25, 0.205, 0.150))
    stains = g.remap(g.noise(45.0, 3.0), 0.5, 0.78)
    colour = g.mix_color(g.math("MULTIPLY", stains, 0.6), colour, (0.09, 0.07, 0.05))
    # The label: a band across the middle of the box, over the top and the front.
    band = g.math("LESS_THAN", g.math("ABSOLUTE", x), BOX[0] * 0.5 - 0.007)
    front = g.math("LESS_THAN", depth, 0.004)   # Blender -Y is the box's front; the band stops at the back edge of the top
    label = g.math("MULTIPLY", band, g.math("GREATER_THAN", g.math("ADD", up, g.math("MULTIPLY", front, 1.0)), BOX[1] - 0.0002))
    label = g.math("MAXIMUM", label, g.math("MULTIPLY", band, g.math("MULTIPLY", g.math("LESS_THAN", depth, -BOX[2] * 0.5 + 0.0002),
                                                                     g.math("GREATER_THAN", up, 0.006))))
    paper = g.mix_color(g.remap(g.noise(300.0, 2.0), 0.3, 0.7), (0.50, 0.46, 0.36), (0.42, 0.38, 0.30))
    # Printed lines: two heavy rules and rows of fine type, as dark bands across the label.
    rows_top = g.math("ABSOLUTE", g.math("SINE", g.math("MULTIPLY", depth, 3.14159 / 0.0052)))
    rows_front = g.math("ABSOLUTE", g.math("SINE", g.math("MULTIPLY", up, 3.14159 / 0.0048)))
    on_top = g.math("GREATER_THAN", up, BOX[1] - 0.0004)
    rows = g.mix_float(on_top, rows_front, rows_top)
    broken = g.remap(g.noise(1.0, 2.0, g.coordinates((1400.0, 40.0, 40.0))), 0.42, 0.5)
    ink = g.math("MULTIPLY", g.math("GREATER_THAN", rows, 0.86), broken, clamp=True)
    ink = g.math("MULTIPLY", ink, g.math("LESS_THAN", g.math("ABSOLUTE", x), BOX[0] * 0.5 - 0.011))
    paper = g.mix_color(g.math("MULTIPLY", ink, 0.85), paper, (0.05, 0.045, 0.045))
    colour = g.mix_color(label, colour, paper)
    worn = g.math("MULTIPLY", g.edges(0.0015, 7.0), g.remap(g.noise(150.0, 3.0), 0.35, 0.7), clamp=True)
    colour = g.mix_color(g.math("MULTIPLY", worn, 0.6), colour, (0.42, 0.37, 0.29))
    grime = g.remap(g.crevices(0.004), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.5), colour, (0.05, 0.04, 0.03))
    normal = g.node("ShaderNodeBevel", {"Radius": 0.0008}, samples=8).outputs["Normal"]
    normal = g.node("ShaderNodeBump", {"Height": fibres, "Strength": 0.15, "Distance": 0.0002, "Normal": normal}).outputs["Normal"]
    g.finish(colour, g.mix_float(label, 0.92, 0.8), 0.0, normal)
    return mat


def build():
    rifle.clear_scene()
    mats = [case_material(), primer_material(), inside_material()]
    centre = LENGTH * 0.5
    profile = [(centre - d * 0.001, r * 0.001) for d, r in PROFILE]
    spans = [1 if k in PRIMER_SPANS else 2 if k in INSIDE_SPANS else 0 for k in range(len(PROFILE) - 1)]
    case = rifle.lathe("case_9x18", profile, mats, origin=(0.0, 0.0, 0.0), segments=24, segment_mats=spans)
    rifle.bevel(case, 0.00025, segments=2, angle=15.0)

    cardboard = cardboard_material()
    w, h, d = BOX
    box = [rifle.box("box_body", -w * 0.5, w * 0.5, 0.0, h, -d * 0.5, d * 0.5, cardboard, 0.0008)]
    # The lid's flap: a second thickness of board folded down the front.
    box.append(rifle.box("box_flap", -w * 0.5 + 0.002, w * 0.5 - 0.002, h - 0.011, h - 0.0005, d * 0.5 - 0.0002, d * 0.5 + 0.0007,
                         cardboard, 0.0003))
    if BAKE:
        rifle.ATLASES.update(ATLASES)
        rifle.bake({"case_9x18": [case], "box_9x18": box})


if __name__ == "__build__":
    build()
