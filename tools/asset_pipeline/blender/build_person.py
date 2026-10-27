"""A person made with MakeHuman's Blender extension (MPFB, CC0 assets), with
the Universal Animation Library's animations (CC0) moved onto their skeleton.
Used for the scavengers and the player's own body (see the "scavenger" and
"player_body" entries in assets.json, exported by export_character.py).

OPTIONS (from the entry's "options" in assets.json):
    macro     MakeHuman's macro sliders, 0..1: gender (1 = male), age (0.5 =
              25 years, 1 = 90), muscle, weight, height, proportions, and
              race {african, asian, caucasian}
    skin      a skin folder under skins/ (e.g. "middleage_caucasian_male")
    eyes      an eye material under eyes/materials/ (e.g. "brown")
    eyebrows  an eyebrows folder (e.g. "eyebrow001")
    hair      a hair folder (e.g. "short02"), or "" for none
    hats      which of the clothes cover the hair (hats, helmets): the hair
              under them is removed, so it doesn't show through
    clothes   clothes folders (e.g. ["male_casualsuit05", "shoes03"])
    dye       {texture name: [r, g, b]}: recolours a texture, keeping its
              pattern ("cargo_pants_diff": [0.2, 0.22, 0.14] for olive drab)
    maxItemTriangles  each clothing item is reduced to at most this many triangles (6000)
    wear      {texture name: [r, g, b]}: multiplies a texture's colours (after
              any dye), to darken and dirty clothes ("shoes03_diffuse": [0.8, 0.75, 0.68])

The person is built with MPFB's "game_engine" skeleton (named like Unreal's
mannequin: pelvis, spine_01..03, neck_01, head, clavicle_l, upperarm_l,
lowerarm_l, hand_l, thigh_l, calf_l, foot_l, ball_l, fingers), stands on
the origin and faces Blender's -Y (+Z in the game), in metres.

Clips named "mixamo:<file name>" come instead from Mixamo FBX files (one
animation each, downloaded "without skin") under assets_src/mixamo/, with
any forward drift taken out.

The animations are moved over bone by bone in world space: each source bone's
rotation away from a reference pose is given to the matching bone of the
person. The reference pose is the library's mannequin with each limb turned to
point the way the person's does at rest (the person stands in an A-pose, the
mannequin in a T-pose), so arms and legs keep their angles. The hips' movement
is scaled by the difference in leg length.

Runs inside Blender (the pipeline sets BLENDER_USER_RESOURCES to its own user
folder, where MPFB and the asset pack are installed) with SOURCES set to the
assets_src/ folder and CLIPS to the library's action names to keep.
"""

import os
from pathlib import Path

import addon_utils
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

SOURCES = Path(globals().get("SOURCES", "assets_src"))
OPTIONS = globals().get("OPTIONS", {})
CLIPS = list(globals().get("CLIPS", []))
LIBRARY = SOURCES / "archives" / "universal_animation_library" / "Animation Library[Standard]" / "Godot" / \
    "AnimationLibrary_Godot_Standard.glb"
MPFB = "bl_ext.user_default.mpfb"

# The library's bones (Rigify's deform bones) and the person's.
BONES = {
    "DEF-hips": "pelvis",
    "DEF-spine.001": "spine_01", "DEF-spine.002": "spine_02", "DEF-spine.003": "spine_03",
    "DEF-neck": "neck_01", "DEF-head": "head",
}
for side, s in (("L", "l"), ("R", "r")):
    BONES.update({
        f"DEF-shoulder.{side}": f"clavicle_{s}", f"DEF-upper_arm.{side}": f"upperarm_{s}",
        f"DEF-forearm.{side}": f"lowerarm_{s}", f"DEF-hand.{side}": f"hand_{s}",
        f"DEF-thigh.{side}": f"thigh_{s}", f"DEF-shin.{side}": f"calf_{s}",
        f"DEF-foot.{side}": f"foot_{s}", f"DEF-toe.{side}": f"ball_{s}",
    })
    for finger in ("index", "middle", "ring", "pinky"):
        for joint in (1, 2, 3):
            BONES[f"DEF-f_{finger}.0{joint}.{side}"] = f"{finger}_0{joint}_{s}"
    for joint in (1, 2, 3):
        BONES[f"DEF-thumb.0{joint}.{side}"] = f"thumb_0{joint}_{s}"

# Bones whose own direction is kept rather than lined up with the library's:
# the library mannequin's collarbones start at the front of the chest and run
# well back to the shoulder, MakeHuman's run out to the side, so lining them up
# would pull the shoulders back. Only how they move is taken over.
KEEP_OWN_DIRECTION = {"clavicle_l", "clavicle_r"}

# Mixamo's bones (without their "mixamorig:" prefix) and the person's.
MIXAMO = {"Hips": "pelvis", "Spine": "spine_01", "Spine1": "spine_02", "Spine2": "spine_03", "Neck": "neck_01", "Head": "head"}
for side, s in (("Left", "l"), ("Right", "r")):
    MIXAMO.update({
        f"{side}Shoulder": f"clavicle_{s}", f"{side}Arm": f"upperarm_{s}", f"{side}ForeArm": f"lowerarm_{s}",
        f"{side}Hand": f"hand_{s}", f"{side}UpLeg": f"thigh_{s}", f"{side}Leg": f"calf_{s}", f"{side}Foot": f"foot_{s}",
        f"{side}ToeBase": f"ball_{s}",
    })
    for finger, theirs in (("index", "Index"), ("middle", "Middle"), ("ring", "Ring"), ("pinky", "Pinky"), ("thumb", "Thumb")):
        for joint in (1, 2, 3):
            MIXAMO[f"{side}Hand{theirs}{joint}"] = f"{finger}_0{joint}_{s}"
MIXAMO_FOLDER = SOURCES / "mixamo"
FRAME_RATE = 30  # Every clip is keyed (and exported) at this rate, whatever its source's

# Which joint each bone points at, for lining the reference pose up.
AIMS = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01", "neck_01": "head"}
for s in ("l", "r"):
    AIMS.update({f"clavicle_{s}": f"upperarm_{s}", f"upperarm_{s}": f"lowerarm_{s}", f"lowerarm_{s}": f"hand_{s}",
                 f"hand_{s}": f"middle_01_{s}", f"thigh_{s}": f"calf_{s}", f"calf_{s}": f"foot_{s}",
                 f"foot_{s}": f"ball_{s}"})
    for finger in ("index", "middle", "ring", "pinky", "thumb"):
        AIMS[f"{finger}_01_{s}"] = f"{finger}_02_{s}"
        AIMS[f"{finger}_02_{s}"] = f"{finger}_03_{s}"


def log(message):
    print(f"[export] {message}", flush=True)


def services():
    addon_utils.enable(MPFB, default_set=True, persistent=False)  # Registered, so it can read its preferences
    from bl_ext.user_default.mpfb.services.humanservice import HumanService
    from bl_ext.user_default.mpfb.services.locationservice import LocationService
    from bl_ext.user_default.mpfb.services.targetservice import TargetService
    return HumanService, LocationService, TargetService


def make_person():
    HumanService, LocationService, TargetService = services()
    data = Path(LocationService.get_user_data())
    macro = TargetService.get_default_macro_info_dict()
    for key, value in OPTIONS.get("macro", {}).items():
        if key == "race":
            macro["race"] = dict(value)
        else:
            macro[key] = value
    human = HumanService.create_human(macro_detail_dict=macro)
    rig = HumanService.add_builtin_rig(human, "game_engine")
    skin = OPTIONS.get("skin", "middleage_caucasian_male")
    HumanService.set_character_skin(str(data / "skins" / skin / f"{skin}.mhmat"), human, skin_type="GAMEENGINE")

    def add(kind, path):
        if not path.exists():
            raise RuntimeError(f"{path} not found (is the MakeHuman asset pack installed?)")
        asset = HumanService.add_mhclo_asset(str(path), human, asset_type=kind, subdiv_levels=0, material_type="GAMEENGINE")
        if not any(slot.material for slot in asset.material_slots):
            # Some community assets do not name their material: use the one beside them.
            materials = sorted(path.parent.glob("*.mhmat"))
            if materials:
                set_material(asset, materials[0])

    add("Eyes", data / "eyes" / "low-poly" / "low-poly.mhclo")
    eyebrows = OPTIONS.get("eyebrows", "eyebrow001")
    add("Eyebrows", data / "eyebrows" / eyebrows / f"{eyebrows}.mhclo")
    if OPTIONS.get("hair"):
        add("Hair", data / "hair" / OPTIONS["hair"] / f"{OPTIONS['hair']}.mhclo")
    for item in OPTIONS.get("clothes", []):
        add("Clothes", data / "clothes" / item / f"{item}.mhclo")
    log(f"person: {skin}, wearing {', '.join(OPTIONS.get('clothes', [])) or 'nothing'}")
    return human, rig


def set_material(obj, mhmat_path):
    from bl_ext.user_default.mpfb.entities.material.mhmaterial import MhMaterial
    from bl_ext.user_default.mpfb.entities.nodemodel.v2.materials.nodewrappergameengine import NodeWrapperGameEngine
    from bl_ext.user_default.mpfb.services.materialservice import MaterialService
    MaterialService.delete_all_materials(obj)
    material = MaterialService.create_empty_material(obj.name, obj)
    mhmat = MhMaterial()
    mhmat.populate_from_mhmat(str(mhmat_path))
    NodeWrapperGameEngine.create_instance(material.node_tree, mhmat=mhmat)
    log(f"{obj.name}: material from {mhmat_path.name}")


def apply_modifiers(obj):
    """Bakes shape keys and the masks (helper geometry, skin under clothes) into the mesh; keeps the armature."""
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    if obj.data.shape_keys:
        bpy.ops.object.shape_key_remove(all=True, apply_mix=True)
    for modifier in list(obj.modifiers):
        if modifier.type != "ARMATURE":
            bpy.ops.object.modifier_move_to_index(modifier=modifier.name, index=0)
            bpy.ops.object.modifier_apply(modifier=modifier.name)


def textures(names, option):
    """The images named in an option ({texture name: value}), by texture name."""
    found = {}
    for image in bpy.data.images:
        for stem in (Path(image.name).stem, Path(image.filepath).stem):
            found.setdefault(stem, image)
    for name in names:
        if name not in found:
            raise RuntimeError(f"{option}: no texture called {name} (textures: {', '.join(sorted(found))})")
    return {name: found[name] for name in names}


def trim_hair(rig, hair_name, hat_names):
    """Removes the hair a hat or helmet covers (it would show through): every
    hair point whose line out from the middle of the head runs into the hat.
    Hair below the brim is kept."""
    from mathutils.bvhtree import BVHTree
    hair = next((o for o in bpy.data.objects if o.type == "MESH" and o.name.endswith("." + hair_name)), None)
    hats = [o for o in bpy.data.objects if o.type == "MESH" and any(o.name.endswith("." + n) for n in hat_names)]
    if hair is None or not hats:
        raise RuntimeError(f"trimming hair: no hair {hair_name} or hats {hat_names}")
    head = rig.data.bones["head"]
    centre = rig.matrix_world @ (head.head_local + (head.tail_local - head.head_local) * 0.45)
    depsgraph = bpy.context.evaluated_depsgraph_get()
    trees = [BVHTree.FromObject(hat, depsgraph) for hat in hats]
    to_hats = [hat.matrix_world.inverted() for hat in hats]
    covered = []
    for vertex in hair.data.vertices:
        point = hair.matrix_world @ vertex.co
        direction = point - centre
        reach = direction.length + 0.08  # Through hair poking out of the hat too
        if reach < 1e-6:
            continue
        for tree, to_hat in zip(trees, to_hats):
            origin = to_hat @ centre
            towards = (to_hat.to_3x3() @ direction).normalized()
            hit = tree.ray_cast(origin, towards, reach)
            if hit[0] is not None:
                covered.append(vertex.index)
                break
    import bmesh
    mesh = bmesh.new()
    mesh.from_mesh(hair.data)
    mesh.verts.ensure_lookup_table()
    bmesh.ops.delete(mesh, geom=[mesh.verts[i] for i in covered], context="VERTS")
    mesh.to_mesh(hair.data)
    mesh.free()
    log(f"{hair.name}: {len(covered)} of its points under {', '.join(hat_names)} removed")


def simplify(obj, budget):
    """Reduces a clothing item to at most `budget` triangles (some community
    items are far more detailed than a game needs). Its skin weights are kept."""
    count = lambda: sum(len(p.vertices) - 2 for p in obj.data.polygons)
    triangles = count()
    after = triangles
    for _ in range(4):  # Seams in the UVs can stop one pass short
        if after <= budget * 1.05:
            break
        modifier = obj.modifiers.new("Simplify", "DECIMATE")
        modifier.ratio = budget / after
        modifier.use_collapse_triangulate = True
        apply_modifiers(obj)
        after = count()
    if after < triangles:
        log(f"{obj.name}: {triangles} triangles reduced to {after}")


def wear(names):
    """Darkens and dirties clothes textures (multiplies their colours)."""
    for stem, image in textures(names, "wear").items():
        r, g, b = names[stem]
        pixels = np.empty(len(image.pixels), dtype=np.float32)
        image.pixels.foreach_get(pixels)
        pixels = pixels.reshape(-1, 4)
        pixels[:, :3] *= np.array([r, g, b], dtype=np.float32)
        image.pixels.foreach_set(pixels.ravel())
        image.pack()
        log(f"worn {stem}: x({r}, {g}, {b})")


def dye(names):
    """Recolours clothes textures: each keeps its pattern and shading (its
    brightness, relative to its average) in the new colour."""
    for stem, image in textures(names, "dye").items():
        colour = np.array(names[stem], dtype=np.float32)
        pixels = np.empty(len(image.pixels), dtype=np.float32)
        image.pixels.foreach_get(pixels)
        pixels = pixels.reshape(-1, 4)
        brightness = pixels[:, :3] @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
        visible = pixels[:, 3] > 0.5
        average = float(brightness[visible].mean()) if visible.any() else float(brightness.mean())
        pixels[:, :3] = np.clip((brightness / max(average, 1e-3))[:, None] * colour[None, :], 0.0, 1.0)
        image.pixels.foreach_set(pixels.ravel())
        image.pack()
        log(f"dyed {stem}: ({colour[0]}, {colour[1]}, {colour[2]})")


# ------------------------------------------------------------- retargeting

def world_rest(armature):
    """Each bone's rest pose in world space (matrix)."""
    return {bone.name: armature.matrix_world @ bone.matrix_local for bone in armature.data.bones}


def reference_pose(source, target, bones):
    """World rotations of the source's bones in a pose matching the target's rest:
    each mapped bone (`bones`: source name -> target name) turned (from the
    root down) to aim where the target's does."""
    rest = world_rest(source)
    target_rest = world_rest(target)
    from_target = {t: s for s, t in bones.items()}
    position = {}
    delta = {}
    for bone in source.data.bones:  # Parents first
        parent = bone.parent
        parent_delta = delta.get(parent.name, Quaternion()) if parent else Quaternion()
        head = rest[bone.name].translation
        if parent:
            position[bone.name] = position[parent.name] + parent_delta @ (head - rest[parent.name].translation)
        else:
            position[bone.name] = head.copy()
        rotation = parent_delta.copy()
        mapped = bones.get(bone.name)
        aim = AIMS.get(mapped) if mapped not in KEEP_OWN_DIRECTION else None
        source_aim = from_target.get(aim)
        if mapped and aim and source_aim:
            current = parent_delta @ (rest[source_aim].translation - head)
            wanted = target_rest[aim].translation - target_rest[mapped].translation
            if current.length > 1e-6 and wanted.length > 1e-6:
                rotation = current.rotation_difference(wanted) @ parent_delta
        delta[bone.name] = rotation
    return {name: delta[name] @ rest[name].to_quaternion() for name in delta}


def retarget(source, target, bones, hips_name, action, name, reference, in_place, source_fps=None):
    """The source's `action` moved onto the target, as a new action called `name`.
    With `in_place`, the hips' drift over the clip (a clip walking forwards)
    is taken out, so the game moves the character itself. A source keyed at
    another frame rate (`source_fps`) is sampled by time, at the scene's rate."""
    scene = bpy.context.scene
    target_fps = scene.render.fps
    step = (source_fps or target_fps) / target_fps  # Source frames per target frame
    source.animation_data_create()
    source.animation_data.action = action
    if hasattr(source.animation_data, "action_slot") and action.slots:
        source.animation_data.action_slot = action.slots[0]
    start, end = (int(round(f)) for f in action.frame_range)

    target_rest = {bone.name: bone.matrix_local.copy() for bone in target.data.bones}
    target_world = target.matrix_world.to_quaternion()
    source_rest = world_rest(source)
    hips = source_rest[hips_name].translation
    leg_scale = (target.matrix_world @ target_rest["pelvis"].translation).z / max(hips.z, 1e-3)
    inverse_reference = {bone: q.inverted() for bone, q in reference.items()}
    to_source = {target_name: source_name for source_name, target_name in bones.items()}

    def show(frame):
        whole = int(frame)
        scene.frame_set(whole, subframe=frame - whole)

    drift = Vector((0.0, 0.0, 0.0))
    if in_place and end > start:
        scene.frame_set(start)
        first = source.matrix_world @ source.pose.bones[hips_name].head
        scene.frame_set(end)
        drift = (source.matrix_world @ source.pose.bones[hips_name].head) - first
        drift.z = 0.0

    result = bpy.data.actions.new(name)
    target.animation_data_create()
    target.animation_data.action = result
    for bone in target.pose.bones:
        bone.rotation_mode = "QUATERNION"

    frames = int((end - start) / step + 1e-4) + 1
    for key in range(frames):
        frame = start + key * step
        show(frame)
        posed = {}
        for bone in target.data.bones:  # Parents first
            bone_name = bone.name
            parent = bone.parent
            rest = target_rest[bone_name]
            source_name = to_source.get(bone_name)
            if source_name:
                world = source.matrix_world.to_quaternion() @ source.pose.bones[source_name].matrix.to_quaternion()
                change = world @ inverse_reference[source_name]
                rotation = target_world.inverted() @ change @ target_world @ rest.to_quaternion()
            elif parent:
                parent_change = posed[parent.name].to_quaternion() @ target_rest[parent.name].to_quaternion().inverted()
                rotation = parent_change @ rest.to_quaternion()
            else:
                rotation = rest.to_quaternion()
            if parent:
                head = posed[parent.name] @ (target_rest[parent.name].inverted() @ rest.translation)
            else:
                head = rest.translation.copy()
            if bone_name == "pelvis":
                moved = source.matrix_world @ source.pose.bones[hips_name].head
                if end > start:
                    moved = moved - drift * ((frame - start) / (end - start))
                offset = (moved - hips) * leg_scale
                head = rest.translation + target.matrix_world.inverted().to_3x3() @ offset
            posed[bone_name] = Matrix.Translation(head) @ rotation.to_matrix().to_4x4()

            pose_bone = target.pose.bones[bone_name]
            parent_posed = posed[parent.name] if parent else Matrix()
            parent_rest = target_rest[parent.name] if parent else Matrix()
            basis = rest.inverted() @ parent_rest @ parent_posed.inverted() @ posed[bone_name]
            location, quaternion, _ = basis.decompose()
            pose_bone.rotation_quaternion = quaternion
            pose_bone.keyframe_insert("rotation_quaternion", frame=start + key)
            if bone_name == "pelvis":
                pose_bone.location = location
                pose_bone.keyframe_insert("location", frame=start + key)
    target.animation_data.action = None
    return result


def import_source(load):
    """Runs `load` (an importer) and returns the new objects, their armature and the new actions."""
    objects_before = set(bpy.data.objects)
    actions_before = set(bpy.data.actions)
    load()
    objects = [o for o in bpy.data.objects if o not in objects_before]
    actions = [a for a in bpy.data.actions if a not in actions_before]
    armature = next(o for o in objects if o.type == "ARMATURE")
    return objects, armature, actions


def remove_source(objects, actions):
    for obj in objects:
        bpy.data.objects.remove(obj, do_unlink=True)
    for action in actions:
        bpy.data.actions.remove(action)


def mixamo_bones(armature):
    """MIXAMO's names matched to the armature's own (they carry a "mixamorig:" prefix)."""
    by_plain = {bone.name.split(":")[-1]: bone.name for bone in armature.data.bones}
    missing = [name for name in MIXAMO if name not in by_plain]
    if missing:
        raise RuntimeError(f"not a Mixamo skeleton (no {', '.join(missing[:5])})")
    return {by_plain[name]: target for name, target in MIXAMO.items()}


def build():
    if not LIBRARY.exists():
        raise RuntimeError(f"{LIBRARY} not found (run the pipeline's fetch first)")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FRAME_RATE
    bpy.context.scene.render.fps_base = 1.0
    human, rig = make_person()

    for obj in [o for o in bpy.data.objects if o.type == "MESH"]:
        apply_modifiers(obj)
    if OPTIONS.get("hair") and OPTIONS.get("hats"):
        trim_hair(rig, OPTIONS["hair"], OPTIONS["hats"])
    budget = OPTIONS.get("maxItemTriangles", 6000)
    for obj in [o for o in bpy.data.objects if o.type == "MESH" and o != human]:
        simplify(obj, budget)
    dye(OPTIONS.get("dye", {}))
    wear(OPTIONS.get("wear", {}))

    # The library's animations, moved onto the person, then removed.
    library_clips = [clip for clip in CLIPS if not clip.startswith("mixamo:")]
    mixamo_clips = [clip for clip in CLIPS if clip.startswith("mixamo:")]
    if library_clips:
        objects, source, actions = import_source(lambda: bpy.ops.import_scene.gltf(filepath=str(LIBRARY)))
        library = {action.name: action for action in actions}
        missing = [clip for clip in library_clips if clip not in library]
        if missing:
            raise RuntimeError(f"not in the animation library: {', '.join(missing)}")
        for action in actions:
            action.name = "library:" + action.name
        reference = reference_pose(source, rig, BONES)
        for clip in library_clips:
            retarget(source, rig, BONES, "DEF-hips", library[clip], clip, reference, in_place=False)
        remove_source(objects, actions)

    # Mixamo clips ("mixamo:<file name>", one FBX each under assets_src/mixamo/), taken in place.
    for clip in mixamo_clips:
        stem = clip[len("mixamo:"):]
        matches = sorted(MIXAMO_FOLDER.rglob(f"{stem}.fbx"))
        if not matches:
            raise RuntimeError(f"{stem}.fbx not found under {MIXAMO_FOLDER}")
        objects, source, actions = import_source(lambda: bpy.ops.import_scene.fbx(filepath=str(matches[0])))
        source_fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base  # The importer sets the file's rate
        bpy.context.scene.render.fps = FRAME_RATE
        bpy.context.scene.render.fps_base = 1.0
        if not actions:
            raise RuntimeError(f"{matches[0].name} has no animation")
        bones = mixamo_bones(source)
        hips = next(name for name, target in bones.items() if target == "pelvis")
        for action in actions:
            action.name = "mixamo:" + action.name
        retarget(source, rig, bones, hips, actions[0], clip, reference_pose(source, rig, bones), in_place=True,
                 source_fps=source_fps)
        remove_source(objects, actions)
    log(f"moved {len(CLIPS)} animations onto the person")


if __name__ == "__build__":
    build()
