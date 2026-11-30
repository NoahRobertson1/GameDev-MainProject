"""Helpers shared by the scripts that build the roadside places
(build_gas_station.py, build_store.py, build_checkpoint.py,
build_logging_camp.py, build_loot.py): boxes, cylinders and prisms placed
through a stack of transforms, so a piece of furniture is written once round
its own origin and stood wherever it is wanted, turned and tipped over.

Everything is in game coordinates (metres, y up, +Z towards the front), as
in build_farmhouse.py, whose material and UV helpers are used. A turn of
`yaw` degrees about the vertical takes +X towards -Z, as the game's does, so
positions and yaws here read the same as in the location files.

Names: every object made inside `with part("door_"):` gets that prefix, which
is how assets.json picks the objects of each separate model.

Collision: the game does not walk on these models; what is solid is the
invisible boxes in the location file. `hit` (and `wall`, for its pieces)
notes one down in whatever transform is current, and `finish`, run with the
environment variable PLACES_COLLIDERS naming a file, writes them all there
as location-file lines (grouped by the names given to `collide`), so the
boxes in data/locations/*.json can be regenerated when a model changes.
Those boxes are all that rays meet (bullets, sight, reaching for things):
the models themselves are not solid. So something to be picked up must lie
on top of a box, never inside one.

Textures: every exported model carries its own copies of the textures it
uses, and the game loads them per model. So the big one-piece models use
textures freely, and the small separate ones (doors, lids, loot) mostly
flat colours (`flat`), which cost nothing.
"""

import importlib.util
import json
import math
import os
from contextlib import contextmanager
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector


def _load_farmhouse_helpers():
    spec = importlib.util.spec_from_file_location("build_farmhouse", Path(__file__).with_name("build_farmhouse.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


house = _load_farmhouse_helpers()

_transforms = [Matrix.Identity(4)]
_prefixes = [""]
_count = [0]
_materials = {}
_colliders = []       # (group, centre, size, yaw degrees, material)
_collide_group = ["walls"]


def start(textures):
    """Empties the scene; `textures` is the folder of AmbientCG downloads."""
    house.TEXTURES = Path(textures)
    house.clear_scene()
    _transforms[:] = [Matrix.Identity(4)]
    _prefixes[:] = [""]
    _count[0] = 0
    _materials.clear()
    _colliders.clear()
    _collide_group[:] = ["walls"]


# ------------------------------------------------------------ transforms

def _turn(yaw=0.0, pitch=0.0, roll=0.0):
    """Game-space rotation: roll about Z, then pitch about X, then yaw about Y (degrees)."""
    y, p, r = math.radians(yaw), math.radians(pitch), math.radians(roll)
    yaw_m = Matrix(((math.cos(y), 0.0, math.sin(y), 0.0), (0.0, 1.0, 0.0, 0.0), (-math.sin(y), 0.0, math.cos(y), 0.0), (0.0, 0.0, 0.0, 1.0)))
    pitch_m = Matrix(((1.0, 0.0, 0.0, 0.0), (0.0, math.cos(p), -math.sin(p), 0.0), (0.0, math.sin(p), math.cos(p), 0.0), (0.0, 0.0, 0.0, 1.0)))
    roll_m = Matrix(((math.cos(r), -math.sin(r), 0.0, 0.0), (math.sin(r), math.cos(r), 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (0.0, 0.0, 0.0, 1.0)))
    return yaw_m @ pitch_m @ roll_m


@contextmanager
def at(position=(0.0, 0.0, 0.0), yaw=0.0, pitch=0.0, roll=0.0):
    """Everything made inside stands at `position`, turned (degrees)."""
    _transforms.append(_transforms[-1] @ Matrix.Translation(Vector(position)) @ _turn(yaw, pitch, roll))
    try:
        yield
    finally:
        _transforms.pop()


@contextmanager
def part(prefix):
    """Everything made inside is named `prefix`..., for assets.json to pick out."""
    _prefixes.append(prefix)
    try:
        yield
    finally:
        _prefixes.pop()


@contextmanager
def collide(group):
    """Collision boxes noted inside are listed under this heading."""
    _collide_group.append(group)
    try:
        yield
    finally:
        _collide_group.pop()


def hit(x0, x1, y0, y1, z0, z1, material=None):
    """Notes a collision box (in the current transform, which may only turn about the vertical)."""
    m = _transforms[-1]
    if abs(m[1][1] - 1.0) > 1e-4:
        return  # Tipped over: the game's boxes only turn about the vertical
    centre = m @ Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    yaw = math.degrees(math.atan2(m[0][2], m[0][0]))
    _colliders.append((_collide_group[-1], tuple(centre), (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), yaw, material))


def finish():
    """Writes the collision boxes noted, if PLACES_COLLIDERS names a file to write them to."""
    target = os.environ.get("PLACES_COLLIDERS")
    if not target:
        return
    order = []
    for name, *_ in _colliders:
        if name not in order:
            order.append(name)
    lines = []
    for group in order:
        lines.append(f"        // {group}")
        for name, centre, size, yaw, material in _colliders:
            if name != group:
                continue
            entry = {"type": "box", "position": [round(v, 3) + 0.0 for v in centre], "size": [round(v, 3) for v in size]}
            if abs(yaw) > 0.01:
                entry["yaw"] = round(yaw, 2)
            entry["visible"] = False
            if material:
                entry["material"] = material
            text = json.dumps(entry).replace("{", "{ ").replace("}", " }").replace("[", "[ ").replace("]", " ]")
            lines.append(f"        {text},")
    Path(target).write_text("\n".join(lines) + "\n", encoding="utf-8")


def _name(base):
    _count[0] += 1
    return f"{_prefixes[-1]}{base}_{_count[0]}"


def _place(point):
    return tuple(_transforms[-1] @ Vector(point))


# ------------------------------------------------------------- materials

def _small_texture(texture_id, size):
    """The texture set scaled down to `size` pixels square, kept beside the download; its id."""
    small_id = f"{texture_id}_{size}"
    folder = house.TEXTURES / small_id
    for suffix in ("Color", "Roughness", "NormalGL"):
        target = folder / f"{small_id}_1K-JPG_{suffix}.jpg"
        if target.exists():
            continue
        folder.mkdir(parents=True, exist_ok=True)
        image = bpy.data.images.load(str(house.TEXTURES / texture_id / f"{texture_id}_1K-JPG_{suffix}.jpg"))
        image.scale(size, size)
        image.file_format = "JPEG"
        image.filepath_raw = str(target)
        image.save()
        bpy.data.images.remove(image)
    return small_id


def tex(name, texture_id, tile, tint=None, size=None):
    """A textured material (an AmbientCG 1K-JPG set), `tile` metres per repeat, multiplied by
    `tint`; `size` scales its images down to that many pixels (512, say) for small things."""
    if name in _materials:
        return _materials[name]
    mat = house.material(name, _small_texture(texture_id, size) if size else texture_id, tile, tint)
    if tint:
        # For previews in Blender only: the exporter takes the image and the tint separately.
        nodes, links = mat.node_tree.nodes, mat.node_tree.links
        bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
        link = bsdf.inputs["Base Color"].links[0]
        image_socket = link.from_socket
        links.remove(link)
        mix = nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        links.new(image_socket, mix.inputs[6])
        mix.inputs[7].default_value = (tint[0], tint[1], tint[2], 1.0)
        links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    _materials[name] = mat
    return mat


def flat(name, colour, roughness=0.6):
    """A plain colour (RGB 0-1), without textures."""
    if name in _materials:
        return _materials[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (colour[0], colour[1], colour[2], 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = 0.0
    mat.diffuse_color = (colour[0], colour[1], colour[2], 1.0)
    mat["tile"] = 1.0
    mat["game_tint"] = [colour[0], colour[1], colour[2], 1.0]
    _materials[name] = mat
    return mat


# ---------------------------------------------------------------- shapes

def solid(corners, mat, name="solid"):
    """Eight corners (the bottom four, then the top four, each counter-clockwise from above)."""
    return house.solid(_name(name), [_place(c) for c in corners], mat)


def box(x0, x1, y0, y1, z0, z1, mat, name="box", solid_as=False):
    """A box; `solid_as` notes a collision box for it too (True, or a material name)."""
    if solid_as:
        hit(x0, x1, y0, y1, z0, z1, None if solid_as is True else solid_as)
    return solid([(x0, y0, z1), (x1, y0, z1), (x1, y0, z0), (x0, y0, z0),
                  (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], mat, name)


def cbox(centre, size, mat, name="box", solid_as=False):
    """A box by its centre and size."""
    (cx, cy, cz), (sx, sy, sz) = centre, size
    return box(cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2, cz - sz / 2, cz + sz / 2, mat, name, solid_as)


def bbox(base, size, mat, name="box", solid_as=False):
    """A box by the middle of its bottom face and size."""
    (cx, y, cz), (sx, sy, sz) = base, size
    return box(cx - sx / 2, cx + sx / 2, y, y + sy, cz - sz / 2, cz + sz / 2, mat, name, solid_as)


def _finish(mesh_name, bm, mat, smooth_faces=()):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for face in smooth_faces:
        face.smooth = True
    mesh = bpy.data.meshes.new(mesh_name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(mesh_name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    house.project_uvs(obj, mat["tile"])
    return obj


def cyl(base, radius, height, mat, segments=12, axis="y", top_radius=None, name="cyl", caps=True):
    """A cylinder (or cone frustum) from the middle of its base along `axis` ("x", "y" or "z")."""
    top_radius = radius if top_radius is None else top_radius
    bm = bmesh.new()

    def ring(distance, r):
        points = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            u, v = r * math.cos(a), r * math.sin(a)
            local = {"y": (u, distance, v), "x": (distance, u, v), "z": (u, v, distance)}[axis]
            points.append(bm.verts.new(house.to_blender(*_place((base[0] + local[0], base[1] + local[1], base[2] + local[2])))))
        return points

    low, high = ring(0.0, radius), ring(height, top_radius)
    sides = []
    for i in range(segments):
        j = (i + 1) % segments
        sides.append(bm.faces.new([low[i], low[j], high[j], high[i]]))
    if caps:
        bm.faces.new(low)
        bm.faces.new(high)
    return _finish(_name(name), bm, mat, sides)


def prism(points, z0, z1, mat, name="prism", plane="xy"):
    """A flat shape extruded: `points` in the "xy" plane from z0 to z1, or in the "zy" plane
    ((z, y) points) from x = z0 to x = z1, or the "xz" plane ((x, z) points) from y = z0 to y = z1."""
    bm = bmesh.new()

    def vertex(a, b, depth):
        local = {"xy": (a, b, depth), "zy": (depth, b, a), "xz": (a, depth, b)}[plane]
        return bm.verts.new(house.to_blender(*_place(local)))

    back = [vertex(a, b, z0) for a, b in points]
    front = [vertex(a, b, z1) for a, b in points]
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    count = len(points)
    for i in range(count):
        j = (i + 1) % count
        bm.faces.new([back[i], back[j], front[j], front[i]])
    return _finish(_name(name), bm, mat)


def wall(x0, z0, x1, z1, y0, y1, thickness, mat, openings=(), name="wall", material=None):
    """A straight wall from (x0, z0) to (x1, z1) (its middle line), with rectangular openings:
    each (from, to, bottom, top), `from` and `to` in metres along the wall from its start,
    `bottom` and `top` heights. The pieces left round the openings are separate boxes, each
    noted as a collision box (of `material`: wood unless the location says otherwise)."""
    length = math.hypot(x1 - x0, z1 - z0)
    yaw = math.degrees(math.atan2(-(z1 - z0), x1 - x0))

    def piece(a, b, low, high):
        box(a, b, low, high, -thickness / 2, thickness / 2, mat, name)
        hit(a, b, low, high, -thickness / 2, thickness / 2, material)

    with at((x0, 0.0, z0), yaw=yaw):
        cursor = 0.0
        for start_at, end_at, bottom, top in sorted(openings):
            if start_at > cursor:
                piece(cursor, start_at, y0, y1)
            if bottom > y0:
                piece(start_at, end_at, y0, bottom)
            if top < y1:
                piece(start_at, end_at, top, y1)
            cursor = end_at
        if cursor < length:
            piece(cursor, length, y0, y1)


# ------------------------------------------------- things used in several places

def oil_drum(mat, rim, lying=False):
    """A 200-litre drum, 0.58 m across and 0.88 m tall, standing on the origin (or lying along X)."""
    axis = "x" if lying else "y"
    base = (-0.44, 0.30, 0.0) if lying else (0.0, 0.0, 0.0)
    cyl(base, 0.29, 0.88, mat, 14, axis=axis, name="drum")
    for along in (0.0, 0.29, 0.58, 0.86):
        ring = (base[0] + along, base[1], base[2]) if lying else (0.0, along, 0.0)
        cyl(ring, 0.30, 0.02, rim, 14, axis=axis, name="drum_rim")


def pallet(mat):
    """A wooden pallet, 1.2 x 1.0 m and 0.14 m high, on the origin."""
    for z in (-0.44, 0.0, 0.44):
        box(-0.6, 0.6, 0.0, 0.1, z - 0.05, z + 0.05, mat, "pallet")
    for i in range(7):
        x = -0.6 + i * 0.185
        box(x, x + 0.09, 0.1, 0.122 + 0.018, -0.5, 0.5, mat, "pallet")


def crate(mat, edge, size=(0.8, 0.5, 0.5)):
    """A nailed-up wooden crate standing on the origin."""
    sx, sy, sz = size
    bbox((0.0, 0.0, 0.0), size, mat, "crate")
    for x in (-sx / 2, sx / 2):
        for z in (-sz / 2, sz / 2):
            bbox((x * 0.97, 0.0, z * 0.97), (0.06, sy + 0.01, 0.06), edge, "crate")


def cardboard_box(mat, tape, size=(0.5, 0.35, 0.4)):
    sx, sy, sz = size
    bbox((0.0, 0.0, 0.0), size, mat, "carton")
    bbox((0.0, sy, 0.0), (sx + 0.002, 0.003, 0.06), tape, "carton")


def sandbag_wall(mat, length, rows=4, depth=0.5, name="sandbag"):
    """Sandbags laid like bricks along X from the origin: each 0.6 x 0.2 x `depth`, a little out of true."""
    bag = 0.6
    count = max(1, int(round(length / bag)))
    for row in range(rows):
        shift = 0.0 if row % 2 == 0 else bag * 0.5
        bags = count if row % 2 == 0 else count - 1
        for i in range(bags):
            x = shift + i * bag + bag * 0.5
            wobble = ((i * 37 + row * 91) % 7 - 3) * 0.012
            with at((x, row * 0.19, wobble), yaw=((i * 13 + row * 5) % 5 - 2) * 1.6):
                prism([(-0.29, 0.03), (-0.22, 0.0), (0.22, 0.0), (0.29, 0.03), (0.29, 0.16), (0.22, 0.2), (-0.22, 0.2), (-0.29, 0.16)],
                      -depth / 2, depth / 2, mat, name)


def bottle(mat, cap, height=0.24, radius=0.035):
    cyl((0.0, 0.0, 0.0), radius, height * 0.68, mat, 8, name="bottle")
    cyl((0.0, height * 0.68, 0.0), radius, height * 0.2, mat, 8, top_radius=radius * 0.4, name="bottle")
    cyl((0.0, height * 0.88, 0.0), radius * 0.42, height * 0.12, cap, 8, name="bottle")


def litter(mats, spots):
    """Flat scraps of paper and card lying about: (x, z, yaw, width, depth, which material)."""
    for x, z, yaw, width, depth, which in spots:
        with at((x, 0.0, z), yaw=yaw):
            box(-width / 2, width / 2, 0.002, 0.008, -depth / 2, depth / 2, mats[which % len(mats)], "litter")
