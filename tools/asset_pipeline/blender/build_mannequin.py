"""The plain mannequin of Quaternius' Universal Animation Library (CC0), with
its animations: a stand-in character while the real people are made (see
the "mannequin" entry in assets.json, exported by export_character.py).

The library's file is used as it is, apart from a stray sphere it carries
and the mannequin's colours, made a neutral grey. The mannequin is 1.83 m
tall, stands on the origin and faces Blender's -Y (+Z in the game).

Runs inside Blender with SOURCES set to the assets_src/ folder.
"""

from pathlib import Path

import bpy

SOURCES = Path(globals().get("SOURCES", "assets_src"))
LIBRARY = SOURCES / "archives" / "universal_animation_library" / "Animation Library[Standard]" / "Godot" / \
    "AnimationLibrary_Godot_Standard.glb"

COLOURS = {"M_Main": (0.42, 0.42, 0.40), "M_Joints": (0.12, 0.12, 0.12)}  # Linear RGB
ROUGHNESS = 0.7


def build():
    if not LIBRARY.exists():
        raise RuntimeError(f"{LIBRARY} not found (run the pipeline's fetch first)")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(LIBRARY))
    for obj in list(bpy.data.objects):
        if obj.type == "MESH" and obj.parent is None:
            bpy.data.objects.remove(obj, do_unlink=True)  # The sphere
    for name, colour in COLOURS.items():
        material = bpy.data.materials[name]
        bsdf = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        bsdf.inputs["Base Color"].default_value = (*colour, 1.0)
        bsdf.inputs["Roughness"].default_value = ROUGHNESS


if __name__ == "__build__":
    build()
