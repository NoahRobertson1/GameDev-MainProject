"""Builds the spent 7.92x57 mm Mauser cartridge case the rifle throws out,
for export_model.py to export (see the "case_792x57" entry in assets.json).

Turned from its profile to the cartridge's published dimensions (CIP): 57 mm
long, 11.95 mm across the rim and the base of the body, tapering to 10.95 mm
at the shoulder and 8.95 mm at the neck, with the extractor groove in front
of the rim, a fired primer (dented by the firing pin) in the base and the
mouth open. Textured by baking, as the rifle is (build_rifle.py, whose
helpers it uses): brass with tarnish, chamber scratches along its length and
powder soot around the neck and shoulder.

Laid out like the rifle, in game coordinates in metres: the case lies along
the Z axis with its mouth towards -Z (as it sits in the chamber) and its
origin halfway along it. Runs inside Blender.
"""

import importlib.util
import math
from pathlib import Path

# Finish: "brass", or "steel" for the lacquered steel cases much German
# wartime ammunition used (grey-green, worn to bare steel on the edges).
CASE_FINISH = "brass"
ATLAS = 512

LENGTH = 0.057


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()

# (distance from the base, radius) in millimetres: from the firing pin's dent
# in the primer out across the base, over the rim and the extractor groove,
# along the body, shoulder and neck to the mouth, then a little way inside.
PROFILE = [
    (0.45, 0.0), (0.35, 0.45), (0.18, 0.85), (0.10, 1.05),  # Firing pin dent
    (0.10, 2.55), (0.25, 2.70),                              # Primer face and its edge
    (0.25, 2.80), (0.00, 2.95),                              # Primer pocket
    (0.00, 5.55), (0.40, 5.975), (1.05, 5.975), (1.35, 5.75),  # Base chamfer and rim
    (1.65, 5.20), (2.05, 5.20), (3.10, 5.92),                # Extractor groove
    (47.65, 5.475),                                          # Body, tapering to the shoulder
    (50.34, 4.475), (56.75, 4.475), (57.00, 4.30),          # Shoulder (20 degrees) and neck
    (57.00, 4.12), (56.80, 4.08), (50.40, 4.08), (49.00, 4.90), (47.00, 5.05), (44.00, 5.00), (44.00, 0.0),  # Inside
]
PRIMER_SPANS = range(0, 5)
INSIDE_SPANS = range(19, len(PROFILE) - 1)


def case_material():
    """Brass (or lacquered steel): tarnished in patches, scratched along its
    length by the chamber, brighter on its edges, sooted by the powder gases
    around the neck and shoulder."""
    mat, g = rifle.new_material("case")
    along = g.node("ShaderNodeSeparateXYZ", {"Vector": g.coordinates()}).outputs["Y"]  # Blender Y is the case's axis
    patches = g.remap(g.noise(180.0, 3.0), 0.3, 0.7)
    edges = g.math("MULTIPLY", g.edges(0.0004, 10.0), g.remap(g.noise(900.0, 3.0), 0.3, 0.7, 0.3, 1.0), clamp=True)
    scratches = g.remap(g.noise(1.0, 3.0, g.coordinates((5000.0, 60.0, 5000.0))), 0.66, 0.8)
    if CASE_FINISH == "steel":
        colour = g.mix_color(patches, (0.075, 0.085, 0.058), (0.10, 0.105, 0.075))
        colour = g.mix_color(edges, colour, (0.42, 0.42, 0.43))
        roughness = g.mix_float(edges, g.remap(patches, 0.0, 1.0, 0.42, 0.55), 0.38)
        metallic = edges
    else:
        colour = g.mix_color(patches, (0.78, 0.53, 0.17), (0.62, 0.40, 0.12))
        colour = g.mix_color(edges, colour, (0.90, 0.68, 0.30))
        roughness = g.mix_float(edges, g.remap(patches, 0.0, 1.0, 0.28, 0.42), 0.22)
        metallic = 1.0
    roughness = g.mix_float(g.math("MULTIPLY", scratches, 0.6), roughness, 0.5)

    # Soot: thickest at the mouth, streaked back along the neck and shoulder.
    streaks = g.remap(g.noise(1.0, 2.0, g.coordinates((600.0, 25.0, 600.0))), 0.3, 0.7)
    soot = g.math("MULTIPLY", g.remap(along, 0.019, 0.0285), g.remap(streaks, 0.0, 1.0, 0.65, 1.0), clamp=True)
    colour = g.mix_color(g.math("MULTIPLY", soot, 0.85), colour, (0.035, 0.03, 0.026))
    roughness = g.mix_float(soot, roughness, 0.75)
    metallic = g.mix_float(soot, metallic, 0.2)

    grime = g.remap(g.crevices(0.002), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.7), colour, (0.03, 0.022, 0.012))

    normal = g.node("ShaderNodeBevel", {"Radius": 0.00015}, samples=8).outputs["Normal"]
    normal = g.node("ShaderNodeBump", {"Height": g.math("MULTIPLY", scratches, -1.0), "Strength": 0.08,
                                       "Distance": 0.0001, "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, metallic, normal)
    return mat


def primer_material():
    """The primer's copper-brass cup, a little redder than the case."""
    mat, g = rifle.new_material("primer")
    colour = g.mix_color(g.remap(g.noise(400.0, 3.0), 0.3, 0.7), (0.68, 0.36, 0.20), (0.52, 0.28, 0.15))
    grime = g.remap(g.crevices(0.0015), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.8), colour, (0.03, 0.02, 0.012))
    g.finish(colour, 0.3, 1.0, g.node("ShaderNodeBevel", {"Radius": 0.0001}, samples=8).outputs["Normal"])
    return mat


def inside_material():
    mat, g = rifle.new_material("case_inside")
    g.finish((0.03, 0.025, 0.02), 0.7, 0.0, g.node("ShaderNodeNewGeometry").outputs["Normal"])
    return mat


def build():
    rifle.clear_scene()
    mats = [case_material(), primer_material(), inside_material()]
    centre = LENGTH * 0.5
    profile = [(centre - d * 0.001, r * 0.001) for d, r in PROFILE]
    spans = [1 if k in PRIMER_SPANS else 2 if k in INSIDE_SPANS else 0 for k in range(len(PROFILE) - 1)]
    case = rifle.lathe("case_792x57", profile, mats, origin=(0.0, 0.0, 0.0), segments=32, segment_mats=spans)
    # Round the shoulder, rim and groove a little so they catch the light.
    rifle.bevel(case, 0.0003, segments=2, angle=15.0)
    if rifle.BAKE:
        rifle.ATLASES["case_792x57"] = ATLAS
        rifle.bake({"case_792x57": [case]})


build()
