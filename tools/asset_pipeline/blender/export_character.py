"""Blender (background) half of the asset pipeline for animated characters:
turns a character made by a build script into one game-ready glTF file with
its mesh, skeleton and animation clips.

    blender --background --factory-startup --python export_character.py -- settings.json

settings.json (written by pipeline.py from assets.json):
    source        the .py build script that makes the character (an armature
                  with the meshes it deforms, and the animations as actions)
    sources_root  assets_src/, where the script finds its downloads (passed to it as SOURCES)
    options       the entry's "options", passed to the script as OPTIONS (it also gets
                  CLIPS, the action names wanted)
    textures_root the AmbientCG download folder (passed to it as TEXTURES)
    output_dir    where <name>.gltf, its .bin and textures/ go
    name          the character's name
    clips         {game name: action name}: the animations to keep, renamed to
                  the names the game asks for ("idle", "walk", ...); every
                  other action is left out
    max_vertices  raylib meshes use 16-bit indices: no mesh may have more
    jpeg_quality  textures without transparency are saved as JPEG at this quality

Materials are simplified as export_model.py does. Characters are exported
as the script lays them out: standing on the origin, in metres, facing the
direction the build script documents.
"""

import importlib.util
import json
import runpy
import sys
from pathlib import Path

import bpy


def load_export_model():
    spec = importlib.util.spec_from_file_location("export_model", Path(__file__).with_name("export_model.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its main() only runs when Blender runs it as the script
    return module


models = load_export_model()
log = models.log


def keep_clips(armature, clips):
    """Renames the wanted actions to their game names and removes the rest."""
    wanted = {action_name: game_name for game_name, action_name in clips.items()}
    missing = set(wanted) - {action.name for action in bpy.data.actions}
    if missing:
        raise RuntimeError(f"actions not found: {', '.join(sorted(missing))}")
    if armature.animation_data:
        armature.animation_data.action = None
        for track in list(armature.animation_data.nla_tracks):
            armature.animation_data.nla_tracks.remove(track)
    for action in list(bpy.data.actions):
        if action.name in wanted:
            action.use_fake_user = True
        else:
            bpy.data.actions.remove(action)
    for action in list(bpy.data.actions):
        action.name = wanted[action.name]
    # The exporter finds an armature's actions through its NLA tracks.
    armature.animation_data_create()
    for action in bpy.data.actions:
        track = armature.animation_data.nla_tracks.new()
        track.name = action.name
        strip = track.strips.new(action.name, int(action.frame_range[0]), action)
        strip.name = action.name
        track.mute = True


def export(armature, meshes, path, jpeg_quality):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in [armature] + meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = armature
    options = dict(
        filepath=str(path),
        export_format="GLTF_SEPARATE",
        export_texture_dir="textures",
        use_selection=True,
        export_apply=False,  # The armature modifier must stay
        export_yup=True,
        export_image_format="JPEG",
        export_materials="EXPORT",
        export_normals=True,
        export_tangents=True,
        export_skins=True,
        export_animations=True,
        export_animation_mode="NLA_TRACKS",
        export_force_sampling=True,
        export_frame_step=1,
        export_reset_pose_bones=True,
        export_morph=False,
        export_cameras=False,
        export_lights=False,
    )
    for quality_option in ("export_image_quality", "export_jpeg_quality"):
        try:
            bpy.ops.export_scene.gltf(**options, **{quality_option: jpeg_quality})
            return
        except TypeError:
            continue
    bpy.ops.export_scene.gltf(**options)


def main():
    settings = json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text(encoding="utf-8"))
    output_dir = Path(settings["output_dir"])
    output_dir.mkdir(parents=True, exist_ok=True)
    runpy.run_path(settings["source"], init_globals={"SOURCES": settings["sources_root"],
                                                     "TEXTURES": settings["textures_root"],
                                                     "OPTIONS": settings.get("options", {}),
                                                     "CLIPS": sorted(set(settings["clips"].values()))},
                   run_name="__build__")

    armatures = [obj for obj in bpy.data.objects if obj.type == "ARMATURE"]
    if len(armatures) != 1:
        raise RuntimeError(f"expected one armature, found {len(armatures)}")
    armature = armatures[0]
    meshes = [obj for obj in bpy.data.objects
              if obj.type == "MESH" and any(m.type == "ARMATURE" and m.object == armature for m in obj.modifiers)]
    if not meshes:
        raise RuntimeError("no meshes are deformed by the armature")

    for obj in meshes:
        models.clean_mesh(obj)
        for slot in obj.material_slots:
            slot.material = models.simplify_material(slot.material)
        vertices = len(obj.data.vertices)
        if vertices > settings["max_vertices"]:
            raise RuntimeError(f"{obj.name}: {vertices} vertices; meshes may have at most {settings['max_vertices']}")
    models.name_images(meshes)
    keep_clips(armature, settings["clips"])

    path = output_dir / f"{settings['name']}.gltf"
    export(armature, meshes, path, settings["jpeg_quality"])
    document = json.loads(path.read_text(encoding="utf-8"))
    triangles = sum(sum(len(p.vertices) - 2 for p in obj.data.polygons) for obj in meshes)
    log(f"{path.name}: {triangles} triangles, {len(armature.data.bones)} bones, "
        f"clips {', '.join(a['name'] for a in document.get('animations', []))}")


main()
