"""Builds the splint (an item: see data/items.json) for export_model.py to
export (the "splint" entry in assets.json): two pale wooden slats, 32 cm
long, laid side by side and bound together near each end with strips of
grubby cloth, as someone would carry one rolled up in a pack. Textured by
baking, as the rifle is (build_rifle.py, whose helpers it uses): the Wood
027 texture, bleached and lighter than the rifle's walnut, and off-white
cotton stained with dirt.

Laid out in game coordinates in metres: lying flat with its origin on the
ground under its middle, the slats along the Z axis. Runs inside Blender.
"""

import importlib.util
from pathlib import Path

ATLAS = 512

LENGTH = 0.32
SLAT_WIDTH = 0.035
SLAT_THICKNESS = 0.008
GAP = 0.004          # Between the two slats
STRAP_WIDTH = 0.028
STRAP_THICKNESS = 0.002
STRAPS = (-0.10, 0.10)  # Where the straps go along the slats


def load_rifle_helpers():
    spec = importlib.util.spec_from_file_location("build_rifle", Path(__file__).with_name("build_rifle.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


rifle = load_rifle_helpers()
rifle.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))  # Where the wood texture is (export_model.py says)


def pine_material():
    """Plain, bleached softwood: the wood texture lightened and less red, its
    edges rounded and a little grimy."""
    mat, g = rifle.new_material("splint_wood")
    coordinates = g.coordinates((4.0, 1.2, 4.0))
    colour = rifle.wood_image(g, "Color", coordinates, False).outputs["Color"]
    colour = g.node("ShaderNodeHueSaturation", {"Color": colour, "Value": 2.1, "Saturation": 0.55}).outputs["Color"]
    grime = g.remap(g.crevices(0.004), 0.15, 0.75)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.5), colour, (0.18, 0.15, 0.11))
    roughness = g.remap(rifle.wood_image(g, "Roughness", coordinates, True).outputs["Color"], 0.0, 1.0, 0.7, 0.9)
    normal = g.node("ShaderNodeNormalMap", {"Color": rifle.wood_image(g, "NormalGL", coordinates, True).outputs["Color"],
                                            "Strength": 0.6}).outputs["Normal"]
    normal = g.node("ShaderNodeBevel", {"Radius": 0.0008, "Normal": normal}, samples=8).outputs["Normal"]
    g.finish(colour, roughness, 0.0, normal)
    return mat


def cloth_material():
    """Off-white cotton, worn grey and stained brown in patches, with a fine weave."""
    mat, g = rifle.new_material("splint_cloth")
    stains = g.remap(g.noise(40.0, 3.0), 0.45, 0.75)
    colour = g.mix_color(g.remap(g.noise(200.0, 2.0), 0.3, 0.7), (0.72, 0.70, 0.64), (0.60, 0.58, 0.53))
    colour = g.mix_color(g.math("MULTIPLY", stains, 0.8), colour, (0.36, 0.27, 0.18))
    weave = g.remap(g.noise(1.0, 1.0, g.coordinates((2500.0, 2500.0, 2500.0))), 0.4, 0.6)
    normal = g.node("ShaderNodeBump", {"Height": weave, "Strength": 0.25, "Distance": 0.0002}).outputs["Normal"]
    g.finish(colour, 0.95, 0.0, normal)
    return mat


def build():
    rifle.clear_scene()
    wood, cloth = pine_material(), cloth_material()
    parts = []
    for side in (-1.0, 1.0):
        x = side * (SLAT_WIDTH + GAP) * 0.5
        parts.append(rifle.box(f"splint_slat_{len(parts)}", x - SLAT_WIDTH * 0.5, x + SLAT_WIDTH * 0.5, 0.0, SLAT_THICKNESS,
                               -LENGTH * 0.5, LENGTH * 0.5, wood, bevel_width=0.0015))
    outer = SLAT_WIDTH + GAP * 0.5
    for z in STRAPS:
        parts.append(rifle.box(f"splint_strap_{len(parts)}", -outer - STRAP_THICKNESS, outer + STRAP_THICKNESS,
                               -STRAP_THICKNESS * 0.5, SLAT_THICKNESS + STRAP_THICKNESS, z - STRAP_WIDTH * 0.5,
                               z + STRAP_WIDTH * 0.5, cloth, bevel_width=0.001))
    if rifle.BAKE:
        rifle.ATLASES["splint"] = ATLAS
        rifle.bake({"splint": parts})


build()
