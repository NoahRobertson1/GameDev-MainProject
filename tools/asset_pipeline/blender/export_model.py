"""Blender (background) half of the asset pipeline: turns a downloaded model
into game-ready glTF files, one per level of detail.

    blender --background --factory-startup --python export_model.py -- settings.json

settings.json (written by pipeline.py from assets.json):
    source        .blend or .gltf file, or a .py build script that makes the model from code
    textures_root for build scripts: where their textures are (passed to them as TEXTURES)
    output_dir    where the .gltf/.bin files and textures/ go
    outputs       list of models to write:
        name      model name; files are <name>_lod<N>.gltf unless a level names its file
        objects   source mesh objects making up the model (default: all); "door_*" wildcards allowed
        exclude   objects to leave out (wildcards allowed)
        pivot     "origin": the first object's origin goes to (0, 0, 0)
                  [x, y, z]: this point (in the source's Blender coordinates) goes there,
                  e.g. a lid's hinge
                  "base":   the middle of the bottom of the model goes to (0, 0, 0)
        levels    list, most detailed first; each is either
                  {"objects": [...]} - these objects instead (e.g. the source's own LODs), or
                  {"decimate": 0.25} - the model with its triangle count reduced to this fraction
                  {"thin": {"materials": [...], "keep": 0.3}} - keep only this share of the
                      connected clusters of those materials' faces (foliage cards); combines
                      with "objects", and with "decimate", which then spares those materials
                  "protect": [...] - materials "decimate" must leave alone (default: the thinned
                      ones); thin branches collapse into flat triangles when decimated
                  plus an optional "file" name
    max_vertices  meshes are split into pieces below this (raylib uses 16-bit indices)
    jpeg_quality  textures without transparency are saved as JPEG at this quality

Every material is replaced by a plain PBR material the game understands
(colour, roughness, normal map), traced from the source's node setup: the
first image feeding each Principled BSDF input (ignoring mix factors, which
only add variation). Where a material mixes or adds shaders, the first
Principled BSDF found is kept. A separate alpha (transparency) image is packed
into the colour image's alpha channel. Materials a build script marks
"game_ready" are exported as they are (e.g. the rifle's baked materials, with
metal and occlusion maps). Vertex colours are removed, and a "UVMap"
attribute that is not a real UV map is converted into one.
"""

import fnmatch
import json
import runpy
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector


def log(message):
    print(f"[export] {message}", flush=True)


# ----------------------------------------------------------------- loading

def load_source(path, textures_root):
    if path.suffix == ".py":
        # A build script (e.g. build_farmhouse.py) that makes the model from code.
        runpy.run_path(str(path), init_globals={"TEXTURES": textures_root}, run_name="__build__")
    elif path.suffix == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(path))
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=str(path))
    # Some source meshes are linked into several collections or hidden; make
    # every object selectable from the scene for the operators below.
    for obj in bpy.data.objects:
        if obj.name not in bpy.context.scene.collection.objects:
            try:
                bpy.context.scene.collection.objects.link(obj)
            except RuntimeError:
                pass
        obj.hide_set(False)
        obj.hide_viewport = False
        obj.hide_select = False


# --------------------------------------------------------------- materials

def upstream_image(socket, visited=None):
    """The first image texture feeding this socket, through any other nodes.
    Mix factors are skipped: they blend in variation masks, not the image itself."""
    visited = visited or set()
    for link in socket.links:
        node = link.from_node
        if node.name in visited:
            continue
        visited.add(node.name)
        if node.type == "TEX_IMAGE" and node.image:
            return node.image
        for input_socket in node.inputs:
            if input_socket.name in ("Fac", "Factor"):
                continue
            image = upstream_image(input_socket, visited)
            if image:
                return image
    return None


def find_principled(node):
    """The Principled BSDF behind a shader node, looking through Mix and Add
    shaders (the first shader input first)."""
    if node.type == "BSDF_PRINCIPLED":
        return node
    if node.type in ("MIX_SHADER", "ADD_SHADER"):
        for socket in node.inputs:
            if socket.type == "SHADER" and socket.links:
                found = find_principled(socket.links[0].from_node)
                if found:
                    return found
    return None


def transparency_image(material):
    """The image used as transparency when a material mixes a Transparent BSDF
    with the rest of its shader (the mix factor), and whether it is inverted
    (Transparent in the second slot means factor 1 = see-through)."""
    output = next((n for n in material.node_tree.nodes if n.type == "OUTPUT_MATERIAL"), None)
    if output is None or not output.inputs["Surface"].links:
        return None, False
    stack = [output.inputs["Surface"].links[0].from_node]
    while stack:
        node = stack.pop()
        if node.type == "MIX_SHADER":
            shaders = [socket.links[0].from_node if socket.links else None for socket in node.inputs[1:3]]
            for slot, shader in enumerate(shaders):
                if shader is not None and shader.type == "BSDF_TRANSPARENT":
                    return upstream_image(node.inputs[0]), slot == 1
            stack.extend(shader for shader in shaders if shader is not None)
        elif node.type == "ADD_SHADER":
            stack.extend(socket.links[0].from_node for socket in node.inputs if socket.links)
    return None, False


def main_principled(material):
    output = next((n for n in material.node_tree.nodes if n.type == "OUTPUT_MATERIAL" and n.is_active_output), None)
    output = output or next((n for n in material.node_tree.nodes if n.type == "OUTPUT_MATERIAL"), None)
    if output is None or not output.inputs["Surface"].links:
        return None
    return find_principled(output.inputs["Surface"].links[0].from_node)


def image_stem(image):
    return Path(bpy.path.abspath(image.filepath)).stem if image.filepath else image.name.rsplit(".", 1)[0]


def pack_alpha(colour, alpha, name, invert=False):
    """A new image: RGB from `colour`, A from `alpha` (its first channel, or 1 minus it)."""
    width, height = colour.size
    if tuple(alpha.size) != (width, height):
        alpha = alpha.copy()
        alpha.scale(width, height)
    rgba = np.empty(width * height * 4, dtype=np.float32)
    colour.pixels.foreach_get(rgba)
    mask = np.empty(width * height * 4, dtype=np.float32)
    alpha.pixels.foreach_get(mask)
    rgba[3::4] = 1.0 - mask[0::4] if invert else mask[0::4]
    packed = bpy.data.images.new(name, width, height, alpha=True)
    packed.pixels.foreach_set(rgba)
    packed.file_format = "PNG"
    packed.alpha_mode = "STRAIGHT"
    return packed


def simplify_material(material):
    if not material or not material.node_tree:
        return material
    if material.get("game_ready"):
        # Already in the game's form (e.g. baked by build_rifle.py, with metal
        # and occlusion maps): exported as it is.
        return material
    principled = main_principled(material)
    if principled is None:
        log(f"material {material.name}: no Principled BSDF found; left as it is")
        return material

    colour = upstream_image(principled.inputs["Base Color"])
    roughness = upstream_image(principled.inputs["Roughness"])
    alpha = upstream_image(principled.inputs["Alpha"])
    invert_alpha = False
    if alpha is None:
        alpha, invert_alpha = transparency_image(material)
    normal = None
    socket = principled.inputs["Normal"]
    while socket.links:
        normal_node = socket.links[0].from_node
        if normal_node.type == "NORMAL_MAP":
            normal = upstream_image(normal_node.inputs["Color"])
            break
        if normal_node.type != "REROUTE":
            break
        socket = normal_node.inputs[0]

    if colour and alpha and alpha != colour:
        colour = pack_alpha(colour, alpha, image_stem(colour) + "_alpha", invert_alpha)
        alpha = colour
    has_alpha = alpha is not None

    simple = bpy.data.materials.new(material.name)
    if "game_tint" in material:
        simple["game_tint"] = list(material["game_tint"])
    simple.use_nodes = True
    nodes = simple.node_tree.nodes
    links = simple.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Metallic"].default_value = 0.0

    def texture(image, non_colour):
        node = nodes.new("ShaderNodeTexImage")
        node.image = image
        if non_colour and image.colorspace_settings.name != "Non-Color":
            image.colorspace_settings.name = "Non-Color"
        return node

    if colour:
        node = texture(colour, False)
        links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
        if has_alpha:
            links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
    if roughness:
        node = texture(roughness, True)
        links.new(node.outputs["Color"], bsdf.inputs["Roughness"])
    if normal:
        node = texture(normal, True)
        normal_map = nodes.new("ShaderNodeNormalMap")
        links.new(node.outputs["Color"], normal_map.inputs["Color"])
        links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    if has_alpha and hasattr(simple, "blend_method"):
        simple.blend_method = "BLEND"
    simple.use_backface_culling = False
    return simple


# ------------------------------------------------------------------ meshes

def clean_mesh(obj):
    mesh = obj.data
    # A "UVMap" attribute made by geometry nodes (2D or 3D vectors on face
    # corners) is not a UV map to exporters; copy it into a real one.
    attribute = mesh.attributes.get("UVMap")
    if attribute is not None and "UVMap" not in mesh.uv_layers:
        if attribute.domain == "CORNER" and attribute.data_type in ("FLOAT2", "FLOAT_VECTOR"):
            size = 2 if attribute.data_type == "FLOAT2" else 3
            values = np.empty(len(attribute.data) * size, dtype=np.float32)
            attribute.data.foreach_get("vector", values)
            uvs = values.reshape(-1, size)[:, :2].ravel()
            mesh.attributes.remove(attribute)
            mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", uvs)
        else:
            log(f"{obj.name}: UVMap attribute is {attribute.data_type} on {attribute.domain}; not converted")
    for colour in list(mesh.color_attributes):
        mesh.color_attributes.remove(colour)


def model_copy(names, pivot):
    """Joins copies of the named objects into one new object (transforms applied)."""
    sources = [bpy.data.objects[name] for name in names]
    copies = []
    for source in sources:
        copy = source.copy()
        copy.data = source.data.copy()
        copy.modifiers.clear()
        bpy.context.scene.collection.objects.link(copy)
        copies.append(copy)

    bpy.ops.object.select_all(action="DESELECT")
    for copy in copies:
        copy.select_set(True)
    bpy.context.view_layer.objects.active = copies[0]
    if len(copies) > 1:
        bpy.ops.object.join()
    model = bpy.context.view_layer.objects.active

    # Move the chosen pivot to the world origin, then bake the transform into the mesh.
    if isinstance(pivot, list):
        model.location -= Vector(pivot)
    elif pivot == "base":
        corners = [model.matrix_world @ Vector(c) for c in model.bound_box]
        base = Vector(((min(c.x for c in corners) + max(c.x for c in corners)) / 2,
                       (min(c.y for c in corners) + max(c.y for c in corners)) / 2,
                       min(c.z for c in corners)))
        model.location -= base
    else:
        model.location -= sources[0].matrix_world.translation
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    clean_mesh(model)
    for slot in model.material_slots:
        slot.material = simplify_material(slot.material)
    return model


def material_indices(obj, names):
    """Slot indices of the named materials (simplified copies get a .001-style suffix)."""
    indices = set()
    for index, slot in enumerate(obj.material_slots):
        if slot.material and any(slot.material.name == n or slot.material.name.startswith(n + ".") for n in names):
            indices.add(index)
    return indices


def thin(obj, materials, keep, seed):
    """Removes a random share of the clusters (connected pieces) of faces with
    these materials, keeping `keep` of them. Meant for foliage cards, which
    decimation would break apart; whole twigs disappear instead."""
    import random

    wanted = material_indices(obj, materials)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    candidates = {face.index for face in bm.faces if face.material_index in wanted}

    random_source = random.Random(seed)
    seen = set()
    removed = []
    clusters = 0
    removed_clusters = 0
    for face in bm.faces:
        if face.index not in candidates or face.index in seen:
            continue
        # Walk the cluster this face belongs to.
        cluster = []
        stack = [face]
        seen.add(face.index)
        while stack:
            current = stack.pop()
            cluster.append(current)
            for edge in current.edges:
                for neighbour in edge.link_faces:
                    if neighbour.index in candidates and neighbour.index not in seen:
                        seen.add(neighbour.index)
                        stack.append(neighbour)
        clusters += 1
        if random_source.random() >= keep:
            removed.extend(cluster)
            removed_clusters += 1

    removed_faces = len(removed)
    bmesh.ops.delete(bm, geom=removed, context="FACES_ONLY")
    loose = [vertex for vertex in bm.verts if not vertex.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()
    log(f"{obj.name}: kept {clusters - removed_clusters} of {clusters} clusters of {', '.join(materials)} "
        f"({removed_faces} faces removed)")


def decimate(obj, ratio, protect=()):
    """Reduces the triangle count to `ratio`, leaving faces with the
    `protect` materials (e.g. foliage cards) untouched."""
    if ratio >= 0.999:
        return
    # Some scans are stored with every face's vertices separate; the decimator
    # cannot collapse edges across such seams, so weld them first (UVs stay
    # with the face corners).
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0001)
    bpy.ops.object.mode_set(mode="OBJECT")

    modifier = obj.modifiers.new("Decimate", "DECIMATE")
    modifier.decimate_type = "COLLAPSE"
    modifier.ratio = ratio
    modifier.use_collapse_triangulate = True
    protected = material_indices(obj, protect)
    if protected:
        group = obj.vertex_groups.new(name="decimate")
        vertices = {v for polygon in obj.data.polygons if polygon.material_index not in protected for v in polygon.vertices}
        group.add(list(vertices), 1.0, "REPLACE")
        modifier.vertex_group = group.name
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    for group in list(obj.vertex_groups):
        obj.vertex_groups.remove(group)


def corner_key(loop, uv):
    """Face corners sharing a vertex and UV become one exported vertex."""
    if uv is None:
        return (loop.vert.index,)
    coordinates = loop[uv].uv
    return (loop.vert.index, round(coordinates.x, 5), round(coordinates.y, 5))


def exported_vertex_estimate(bm, faces):
    """Vertices after export, where corners with different UVs become separate vertices."""
    uv = bm.loops.layers.uv.active
    return len({corner_key(loop, uv) for face in faces for loop in face.loops})


def split_large(obj, limit):
    """Splits into pieces each under `limit` exported vertices, keeping
    neighbouring faces together. Returns the resulting objects."""
    pieces = [obj]
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    if exported_vertex_estimate(bm, bm.faces) <= limit:
        bm.free()
        return pieces

    # Grow groups face by face, in the mesh's own order (which follows its structure).
    uv = bm.loops.layers.uv.active
    groups = []
    current = []
    keys = set()
    for face in bm.faces:
        face_keys = {corner_key(loop, uv) for loop in face.loops}
        if len(keys | face_keys) > limit and current:
            groups.append(current)
            current = []
            keys = set()
        current.append(face.index)
        keys |= face_keys
    groups.append(current)
    bm.free()

    # Remember each face's group in an attribute: face indices change as pieces are separated.
    face_group = [0] * len(obj.data.polygons)
    for group_index, group in enumerate(groups):
        for face_index in group:
            face_group[face_index] = group_index
    attribute = obj.data.attributes.new("split_group", "INT", "FACE")
    attribute.data.foreach_set("value", face_group)

    for group_index in range(1, len(groups)):
        before = set(bpy.context.scene.objects)
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        edit = bmesh.from_edit_mesh(obj.data)
        layer = edit.faces.layers.int.get("split_group")
        for face in edit.faces:
            face.select_set(False)
        for face in edit.faces:
            if face[layer] == group_index:
                face.select_set(True)
        edit.select_flush_mode()
        bmesh.update_edit_mesh(obj.data)
        bpy.ops.mesh.separate(type="SELECTED")
        bpy.ops.object.mode_set(mode="OBJECT")
        pieces.extend(set(bpy.context.scene.objects) - before)

    for piece in pieces:
        piece.data.attributes.remove(piece.data.attributes["split_group"])
    return pieces


# ------------------------------------------------------------------ export

def name_images(objects):
    """Image files are named after their source file, e.g. rock_diff_1k.jpg."""
    for obj in objects:
        for slot in obj.material_slots:
            if not slot.material or not slot.material.node_tree:
                continue
            for node in slot.material.node_tree.nodes:
                if node.type == "TEX_IMAGE" and node.image:
                    node.image.name = image_stem(node.image)


def limit_images(objects, limit):
    """"textureSize": no image is exported bigger than this along its longer
    side (small plants and stones do not need the source's full resolution,
    and every model file carries its own copies). Done here, last: changing
    an image's colour space reads its file again, undoing any earlier scaling."""
    if not limit:
        return
    for obj in objects:
        for slot in obj.material_slots:
            if not slot.material or not slot.material.node_tree:
                continue
            for node in slot.material.node_tree.nodes:
                if node.type == "TEX_IMAGE" and node.image:
                    width, height = node.image.size
                    if max(width, height) > limit:
                        factor = limit / max(width, height)
                        node.image.scale(max(1, round(width * factor)), max(1, round(height * factor)))


def export(objects, path, jpeg_quality):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    options = dict(
        filepath=str(path),
        export_format="GLTF_SEPARATE",
        export_texture_dir="textures",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_image_format="JPEG",  # Images with transparency stay PNG
        export_materials="EXPORT",
        export_normals=True,
        export_tangents=True,  # The lit shader needs them for normal maps
        export_animations=False,
        export_skins=False,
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


def apply_tints(objects, path):
    """Materials marked with a "game_tint" get it as their glTF colour factor
    (the game multiplies the texture by it), e.g. painted or darkened wood."""
    tints = {slot.material.name: list(slot.material["game_tint"])
             for obj in objects for slot in obj.material_slots
             if slot.material and "game_tint" in slot.material}
    if not tints:
        return
    document = json.loads(path.read_text(encoding="utf-8"))
    for entry in document.get("materials", []):
        if entry.get("name") in tints:
            entry.setdefault("pbrMetallicRoughness", {})["baseColorFactor"] = tints[entry["name"]]
    path.write_text(json.dumps(document, indent=2), encoding="utf-8")


def matching(patterns, names):
    """Object names matching any of the patterns ("door_*" style wildcards allowed)."""
    return [name for name in names if any(fnmatch.fnmatchcase(name, pattern) for pattern in patterns)]


def triangle_count(objects):
    return sum(sum(len(p.vertices) - 2 for p in obj.data.polygons) for obj in objects)


def main():
    settings = json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text(encoding="utf-8"))
    source = Path(settings["source"])
    output_dir = Path(settings["output_dir"])
    output_dir.mkdir(parents=True, exist_ok=True)
    load_source(source, settings.get("textures_root", ""))
    all_meshes = [obj.name for obj in bpy.data.objects if obj.type == "MESH"]

    for output in settings["outputs"]:
        default_objects = matching(output.get("objects", ["*"]), all_meshes)
        excluded = set(matching(output.get("exclude", []), all_meshes))
        pivot = output.get("pivot", "origin")
        for index, level in enumerate(output["levels"]):
            chosen = matching(level["objects"], all_meshes) if "objects" in level else default_objects
            names = [name for name in chosen if name not in excluded]
            model = model_copy(names, pivot)
            if output.get("tint"):
                # "tint": [r, g, b] multiplies the model's colours in the game (a sandy rock made grey, say).
                for slot in model.material_slots:
                    if slot.material:
                        slot.material["game_tint"] = list(output["tint"]) + [1.0]
            thinning = level.get("thin")
            if thinning:
                thin(model, thinning["materials"], thinning["keep"], thinning.get("seed", 1))
            protect = level.get("protect", thinning["materials"] if thinning else [])
            decimate(model, level.get("decimate", 1.0), protect)
            model.name = f"{output['name']}_lod{index}"
            pieces = split_large(model, settings["max_vertices"])
            name_images(pieces)
            limit_images(pieces, settings.get("max_texture"))
            file_name = level.get("file", f"{output['name']}_lod{index}") + ".gltf"
            export(pieces, output_dir / file_name, settings["jpeg_quality"])
            apply_tints(pieces, output_dir / file_name)
            log(f"{file_name}: {triangle_count(pieces)} triangles in {len(pieces)} mesh(es)")
            for piece in pieces:
                bpy.data.objects.remove(piece, do_unlink=True)


if __name__ == "__main__":  # export_character.py loads this file for its helpers
    main()
