"""Builds the timber bridge that carries the road over the river
(data/locations/bridge.json) for export_model.py to export (the
"timber_bridge" entry in assets.json).

A forest-road bridge of the plainest kind: dry-stone abutments built square
to the river (so askew to the road), with wing walls holding the road's
embankment back; five log stringers with the bark left on; a deck of sawn
planks of uneven widths, greyed by the weather (three newer, browner ones
where rotten planks were replaced), with two tracks of running boards for
wheels; kerb logs along the edges; and handrails of peeled poles on posts,
braced in the end bays. Nothing is quite straight or square.

Game coordinates (metres, y up). The origin is on the river bed where the
road's centre line crosses mid-stream, and the road runs along Z. The road
falls towards +Z, and the deck with it: its top is DECK_Y above the origin
at z = 0 and falls SLOPE for each metre of z (2.84 m at the -Z end, 2.06 m
at the +Z end), meeting the road at both ends.

    deck        x -2.45..2.45, z -5.62..5.02
    abutments   faces from (-3.1, -4.1) to (3.1, -2.4) and from (-3.1, 1.4) to
                (3.1, 3.1), about 1.6 m thick, wings flaring back from their ends
    rails       posts at x = +-2.52, the top rail 1.02 m above the deck

What is solid is the invisible boxes in the location file; run with
PLACES_COLLIDERS set to write them out (see places.py). The deck is a run
of level slabs, each a little lower than the last.

Textures: Rock 064 is itself a mossy dry-stone wall, so the abutments are
plain walls with an uneven face, and loose coping stones along their tops.
Every board and peeled pole takes one plank's strip of Planks 037 A (it has
16 rows of planks), turned grey for the weathered ones (a copy of the
texture made here, kept beside the download).
"""

import importlib.util
import math
import random
import shutil
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector


def _load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


P = _load("places")
house = P.house

DECK_Y = 2.43        # The deck's top above the origin at z = 0
SLOPE = 0.0736       # It falls this much for each metre towards +Z
DECK_Z0, DECK_Z1 = -5.62, 5.02
HALF_WIDTH = 2.45
PLANK = 0.055        # Deck planks' thickness
STRINGER = 0.18      # Stringers' radius
RAIL_X = 2.52
POSTS = (-5.35, -3.2, -1.05, 1.1, 3.25, 4.75)
ROWS = 16            # Rows of planks in Planks037A
STONE_TILE = 1.7

rng = random.Random(8)


def deck_y(z):
    return DECK_Y - SLOPE * z


# ------------------------------------------------------------------ textures

def weathered_planks():
    """A grey, sun-bleached copy of Planks037A, kept beside the download; its id."""
    source, target = "Planks037A", "Planks037A_weathered"
    folder = house.TEXTURES / target
    folder.mkdir(parents=True, exist_ok=True)
    for suffix in ("Roughness", "NormalGL"):
        copy = folder / f"{target}_1K-JPG_{suffix}.jpg"
        if not copy.exists():
            shutil.copyfile(house.TEXTURES / source / f"{source}_1K-JPG_{suffix}.jpg", copy)
    colour = folder / f"{target}_1K-JPG_Color.jpg"
    if not colour.exists():
        import numpy
        image = bpy.data.images.load(str(house.TEXTURES / source / f"{source}_1K-JPG_Color.jpg"))
        pixels = numpy.empty(image.size[0] * image.size[1] * 4, dtype=numpy.float32)
        image.pixels.foreach_get(pixels)
        pixels = pixels.reshape(-1, 4)
        grey = pixels[:, 0] * 0.3 + pixels[:, 1] * 0.59 + pixels[:, 2] * 0.11
        # Mostly grey, a little of the brown left, lighter, and the darkest cracks kept dark.
        for channel, cast in enumerate((1.0, 0.985, 0.94)):
            mixed = pixels[:, channel] * 0.28 + grey * cast * 0.72
            pixels[:, channel] = numpy.clip(mixed * 1.75 + 0.015, 0.0, 1.0)
        image.pixels.foreach_set(pixels.reshape(-1))
        image.file_format = "JPEG"
        image.filepath_raw = str(colour)
        image.save()
        bpy.data.images.remove(image)
    return target


# -------------------------------------------------------------------- meshes

def mesh(name, points, faces, mat, smooth=()):
    """An object from game-space points and faces: each face a list of (point index, (u, v)).
    Faces must close a solid: their normals are turned outwards."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    verts = [bm.verts.new(house.to_blender(*P._place(point))) for point in points]
    made = []
    for index, face in enumerate(faces):
        try:
            f = bm.faces.new([verts[i] for i, _ in face])
        except ValueError:
            continue
        uvs = {verts[i]: uv for i, uv in face}
        for loop in f.loops:
            loop[uv_layer].uv = uvs[loop.vert]
        f.smooth = index in smooth
        made.append(f)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    data = bpy.data.meshes.new(name)
    bm.to_mesh(data)
    bm.free()
    obj = bpy.data.objects.new(P._name(name), data)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def _basis(direction):
    """Two unit vectors square to `direction` (the first as level as can be)."""
    d = Vector(direction).normalized()
    side = d.cross(Vector((0.0, 1.0, 0.0)))
    if side.length < 1e-4:
        side = Vector((1.0, 0.0, 0.0))
    side.normalize()
    return d, side, side.cross(d).normalized()


def pole(start, end, radius, end_radius, mat, cap, segments=8, wobble=0.012, strip=None, name="pole"):
    """A round timber from `start` to `end`, never quite straight or even. `strip` is the row of
    the plank texture a peeled pole wears (None: bark, wrapped once round)."""
    start, end = Vector(start), Vector(end)
    length = (end - start).length
    d, side, up = _basis(end - start)
    rings = max(2, int(math.ceil(length / 0.7)) + 1)
    points, faces, smooth = [], [], set()
    phase = rng.uniform(0.0, 6.28)
    u0 = rng.random()
    twist = rng.uniform(0.0, 6.28)
    for ring in range(rings):
        t = ring / (rings - 1)
        bend = math.sin(t * math.pi)  # The ends stay where they were asked for
        centre = start + d * (length * t) + side * (wobble * bend * math.sin(phase + t * 5.0)) + \
            up * (wobble * bend * math.cos(phase * 1.7 + t * 4.0))
        r = (radius + (end_radius - radius) * t) * rng.uniform(0.96, 1.04)
        for k in range(segments):
            a = twist + 2.0 * math.pi * k / segments
            points.append(centre + (side * math.cos(a) + up * math.sin(a)) * r)
    for ring in range(rings - 1):
        for k in range(segments):
            a, b = ring * segments + k, ring * segments + (k + 1) % segments
            c, e = b + segments, a + segments

            def uv(r_index, k_index):
                along = length * r_index / (rings - 1)
                if strip is None:
                    return (u0 + k_index / segments, along / max(0.6, radius * 6.0))  # The bark's grain runs up the texture
                return (u0 + along / 6.0, (strip + 0.08 + 0.84 * k_index / segments) / ROWS)

            faces.append([(a, uv(ring, k)), (b, uv(ring, k + 1)), (c, uv(ring + 1, k + 1)), (e, uv(ring + 1, k))])
            smooth.add(len(faces) - 1)
    obj = mesh(name, points, faces, mat, smooth)
    # The cut ends, a separate piece: closing the pole with them would need the bark's texture.
    for ring, centre in ((0, start), (rings - 1, end)):
        ring_points = points[ring * segments:(ring + 1) * segments]
        tip = centre + d * (0.004 if ring else -0.004)
        back = centre + d * (-0.01 if ring else 0.01)
        cap_points = ring_points + [tip, back]
        cap_faces = []
        for k in range(segments):
            j = (k + 1) % segments
            cap_faces.append([(k, (0.5, 0.5)), (j, (0.5, 0.5)), (segments, (0.5, 0.5))])
            cap_faces.append([(j, (0.5, 0.5)), (k, (0.5, 0.5)), (segments + 1, (0.5, 0.5))])
        mesh(name + "_end", cap_points, cap_faces, cap)
    return obj


def board(centre, along, across, length, width, thickness, mat, lift=(0.0, 0.0), name="board", u_per_metre=0.125):
    """A sawn board: `along` its length, `across` its width, its ends lifted by `lift` (warped).
    It wears one plank's strip of the texture."""
    centre = Vector(centre)
    a, w = Vector(along).normalized(), Vector(across).normalized()
    n = w.cross(a).normalized()
    if n.y < 0.0:
        n = -n
    row = rng.randrange(ROWS)
    u0 = rng.random()
    v0, v1 = (row + 0.06) / ROWS, (row + 0.94) / ROWS
    stations = (-0.5, -0.2, 0.2, 0.5)
    lifts = (lift[0], lift[0] * 0.15, lift[1] * 0.15, lift[1])
    points = []
    for s, raised in zip(stations, lifts):
        base = centre + a * (length * s) + n * raised
        # Corners: bottom near, bottom far, top far, top near (a hair narrower on top: worn edges)
        points += [base - w * (width / 2) - n * (thickness / 2), base + w * (width / 2) - n * (thickness / 2),
                   base + w * (width / 2 - 0.004) + n * (thickness / 2), base - w * (width / 2 - 0.004) + n * (thickness / 2)]
    faces = []
    for i in range(len(stations) - 1):
        ua, ub = u0 + length * (stations[i] + 0.5) * u_per_metre, u0 + length * (stations[i + 1] + 0.5) * u_per_metre
        p, q = i * 4, (i + 1) * 4
        faces.append([(p + 3, (ua, v0)), (p + 2, (ua, v1)), (q + 2, (ub, v1)), (q + 3, (ub, v0))])                 # top
        faces.append([(p + 0, (ua, v0)), (q + 0, (ub, v0)), (q + 1, (ub, v1)), (p + 1, (ua, v1))])                 # bottom
        edge = thickness / width * (v1 - v0)
        faces.append([(p + 0, (ua, v0)), (p + 3, (ua, v0 + edge)), (q + 3, (ub, v0 + edge)), (q + 0, (ub, v0))])   # near edge
        faces.append([(p + 1, (ua, v1)), (q + 1, (ub, v1)), (q + 2, (ub, v1 - edge)), (p + 2, (ua, v1 - edge))])   # far edge
    last = (len(stations) - 1) * 4
    for p in (0, last):
        ue = u0 + (0.0 if p == 0 else length * u_per_metre)
        faces.append([(p + 0, (ue, v0)), (p + 1, (ue, v1)), (p + 2, (ue + 0.01, v1)), (p + 3, (ue + 0.01, v0))])
    return mesh(name, points, faces, mat)


def stone(centre, size, yaw, mat, name="stone"):
    """A rough block: a box with every corner knocked out of true."""
    sx, sy, sz = size
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    points = []
    for iy in (-0.5, 0.5):
        for ix, iz in ((-0.5, 0.5), (0.5, 0.5), (0.5, -0.5), (-0.5, -0.5)):
            x = ix * sx * rng.uniform(0.78, 1.0)
            y = iy * sy * rng.uniform(0.75, 1.0)
            z = iz * sz * rng.uniform(0.78, 1.0)
            points.append((centre[0] + x * c + z * s, centre[1] + y, centre[2] - x * s + z * c))
    ou, ov = rng.random(), rng.random()

    def face(indices, axes):
        out = []
        for i in indices:
            p = points[i]
            out.append((i, (ou + p[axes[0]] / STONE_TILE, ov + p[axes[1]] / STONE_TILE)))
        return out

    faces = [face((0, 3, 2, 1), (0, 2)), face((4, 5, 6, 7), (0, 2)), face((0, 1, 5, 4), (0, 1)),
             face((1, 2, 6, 5), (2, 1)), face((2, 3, 7, 6), (0, 1)), face((3, 0, 4, 7), (2, 1))]
    return mesh(name, points, faces, mat)


def wall(start, end, thickness, bottom, top_start, top_end, mat, coping=True, group=None, name="wall"):
    """A dry-stone wall whose face runs from `start` to `end` ((x, z) points), its body
    `thickness` behind the face (to the left of that direction for a positive thickness), leaning
    back a little as it rises, its face uneven, with loose stones along its top."""
    (x0, z0), (x1, z1) = start, end
    length = math.hypot(x1 - x0, z1 - z0)
    yaw = math.degrees(math.atan2(-(z1 - z0), x1 - x0))
    # In the wall's own frame x runs along the face, and z = 0 is the face; the body is at
    # z from 0 to -thickness (a positive thickness: to the left of the direction of travel).
    back = -thickness
    out = 1.0 if thickness > 0.0 else -1.0  # Which way the face looks along z
    nx = max(2, int(round(length / 0.22)))
    ny = max(3, int(round((max(top_start, top_end) - bottom) / 0.22)))
    phases = [rng.uniform(0.0, 6.28) for _ in range(4)]
    seed_u, seed_v = rng.random(), rng.random()

    def top(x):
        return top_start + (top_end - top_start) * x / length

    def face_point(i, j, front):
        x = length * i / nx
        y = bottom + (top(x) - bottom) * j / ny
        if not front:
            return (x, y, back)
        rough = 0.05 * math.sin(3.3 * x + phases[0]) * math.sin(4.1 * y + phases[1]) + \
            0.035 * math.sin(9.1 * x + phases[2]) * math.sin(10.3 * y + phases[3]) + rng.uniform(-0.012, 0.012)
        lean = 0.1 * (top(x) - y)
        return (x, y, out * (lean + rough + 0.03))

    with P.at((x0, 0.0, z0), yaw=yaw):
        points, faces, smooth = [], [], set()
        index = {}
        for front in (True, False):
            for i in range(nx + 1):
                for j in range(ny + 1):
                    index[(front, i, j)] = len(points)
                    points.append(face_point(i, j, front))

        def uv_face(p):
            return (seed_u + p[0] / STONE_TILE, seed_v + p[1] / STONE_TILE)

        def uv_top(p):
            return (seed_u + p[0] / STONE_TILE, seed_v + p[2] / STONE_TILE)

        def uv_end(p):
            return (seed_u + p[2] / STONE_TILE, seed_v + p[1] / STONE_TILE)

        def quad(corners, uv):
            faces.append([(c, uv(points[c])) for c in corners])

        for front in (True, False):
            for i in range(nx):
                for j in range(ny):
                    quad([index[(front, i, j)], index[(front, i + 1, j)], index[(front, i + 1, j + 1)], index[(front, i, j + 1)]], uv_face)
                    if front:
                        smooth.add(len(faces) - 1)
        for i in range(nx):
            for j in (0, ny):
                quad([index[(True, i, j)], index[(True, i + 1, j)], index[(False, i + 1, j)], index[(False, i, j)]], uv_top)
        for j in range(ny):
            for i in (0, nx):
                quad([index[(True, i, j)], index[(True, i, j + 1)], index[(False, i, j + 1)], index[(False, i, j)]], uv_end)
        mesh(name, points, faces, mat, smooth)

        if coping:
            x = 0.0
            while x < length - 0.15:
                size = (rng.uniform(0.32, 0.62), rng.uniform(0.11, 0.2), min(abs(thickness) * 1.05, rng.uniform(0.42, 0.6)))
                size = (min(size[0], length - x + 0.1), size[1], size[2])
                middle = x + size[0] / 2
                stone((middle, top(middle) + size[1] * 0.38, out * (0.03 - size[2] / 2 + rng.uniform(0.0, 0.06))), size,
                      rng.uniform(-7.0, 7.0), mat, "coping")
                x += size[0] + rng.uniform(0.0, 0.03)
        if group:
            with P.collide(group):
                low, high = min(top_start, top_end), max(top_start, top_end)
                z_low, z_high = min(0.0, back), max(0.0, back)
                P.hit(0.0, length, bottom, low + (high - low) * 0.5, z_low, z_high, "rock")


# ---------------------------------------------------------------- the bridge

def abutment(face_start, face_end, behind, cheek_top, wing_ends, group, stone_mat):
    """An abutment across the road: the seat the stringers lie on, a higher cheek either side
    of the deck, and a wing wall flaring back from each end. `behind` is +1 or -1: which way
    along Z the bank lies."""
    (xa, za), (xb, zb) = face_start, face_end

    def on_face(x):
        return (x, za + (zb - za) * (x - xa) / (xb - xa))

    def seat(point):
        return deck_y(point[1] + behind * 0.3) - PLANK - 2.0 * STRINGER + 0.03

    thickness = 1.6 if behind < 0 else -1.6  # The body goes towards the bank
    left, right = on_face(-2.62), on_face(2.62)
    wall(left, right, thickness, -0.5, seat(left), seat(right), stone_mat, coping=False, group=group)
    wall(face_start, left, thickness, -0.5, cheek_top(za), cheek_top(left[1]), stone_mat, group=group)
    wall(right, face_end, thickness, -0.5, cheek_top(right[1]), cheek_top(zb), stone_mat, group=group)
    # A back wall behind the seat, up to the road, seen between the stringers.
    back_left, back_right = (left[0], left[1] + behind * 0.75), (right[0], right[1] + behind * 0.75)
    wall(back_left, back_right, thickness * 0.5, 1.0, cheek_top(back_left[1]) - PLANK - 0.02, cheek_top(back_right[1]) - PLANK - 0.02,
         stone_mat, coping=False)
    (wing_a, top_a), (wing_b, top_b) = wing_ends
    wall(wing_a, face_start, 0.55 if behind < 0 else -0.55, -0.5, top_a, cheek_top(za), stone_mat, group=group)
    wall(face_end, wing_b, 0.55 if behind < 0 else -0.55, -0.5, cheek_top(zb), top_b, stone_mat, group=group)


def build():
    P.start(globals().get("TEXTURES", "assets_src/ambientcg"))
    grey = house.material("bridge_grey_wood", weathered_planks(), 1.0)
    brown = house.material("bridge_new_wood", "Planks037A", 1.0, (1.0, 0.93, 0.85))
    bark = house.material("bridge_bark", P._small_texture("Bark014", 512), 1.0, (0.5, 0.53, 0.53))
    stone_mat = house.material("bridge_stone", "Rock064", STONE_TILE, (0.9, 0.9, 0.88))
    cut = P.flat("bridge_cut_wood", (0.36, 0.31, 0.25), 0.85)

    # ---- Abutments, square to the river and so askew to the road.
    def cheek(z):
        return deck_y(z) - 0.05

    abutment((-3.1, -4.1), (3.1, -2.4), -1, cheek, (((-4.9, -6.6), 2.25), ((5.0, -5.2), 2.0)), "The abutment at the -Z end", stone_mat)
    abutment((-3.1, 1.4), (3.1, 3.1), 1, cheek, (((-5.0, 4.0), 1.9), ((4.9, 6.0), 1.6)), "The abutment at the +Z end", stone_mat)

    # ---- Stringers: logs with the bark on, butts at alternate ends.
    for number, x in enumerate((-2.25, -1.12, 0.0, 1.12, 2.25)):
        radii = (STRINGER + 0.012, STRINGER - 0.014) if number % 2 == 0 else (STRINGER - 0.014, STRINGER + 0.012)
        z0, z1 = DECK_Z0 + 0.1 + rng.uniform(-0.05, 0.05), DECK_Z1 - 0.1 + rng.uniform(-0.05, 0.05)
        pole((x, deck_y(z0) - PLANK - STRINGER, z0), (x, deck_y(z1) - PLANK - STRINGER, z1), radii[0], radii[1], bark, cut,
             segments=12, wobble=0.01, name="stringer")

    # ---- The deck: planks across, no two alike.
    down = Vector((0.0, -SLOPE, 1.0)).normalized()
    z = DECK_Z0
    count = 0
    while z < DECK_Z1 - 0.12:
        width = min(rng.uniform(0.15, 0.24), DECK_Z1 - z)
        left = -HALF_WIDTH + rng.uniform(-0.07, 0.06)
        right = HALF_WIDTH + rng.uniform(-0.06, 0.07)
        middle = z + width / 2
        skew = math.radians(rng.uniform(-0.5, 0.5))
        lift = (rng.uniform(0.0, 0.01), rng.uniform(0.0, 0.01))
        if rng.random() < 0.12:
            lift = (rng.uniform(0.015, 0.03), lift[1]) if rng.random() < 0.5 else (lift[0], rng.uniform(0.015, 0.03))
        new = count in (9, 10, 31)  # Replaced planks, not yet grey
        board(((left + right) / 2, deck_y(middle) - PLANK / 2 + rng.uniform(-0.004, 0.003), middle),
              (math.cos(skew), 0.0, math.sin(skew)), down, right - left, width, PLANK, brown if new else grey, lift, "plank")
        z += width + rng.uniform(0.005, 0.018)
        count += 1

    # ---- Running boards under each wheel, laid lengthwise in staggered lengths.
    for track in (-0.95, 0.95):
        for strip in range(3):
            x = track + (strip - 1) * 0.215
            z = DECK_Z0 + 0.06 + rng.uniform(0.0, 0.1)
            while z < DECK_Z1 - 0.3:
                length = min(rng.uniform(2.6, 3.9), DECK_Z1 - 0.05 - z)
                middle = z + length / 2
                board((x + rng.uniform(-0.006, 0.006), deck_y(middle) + 0.022 + rng.uniform(0.0, 0.006), middle), down, (1.0, 0.0, 0.0),
                      length, 0.2 + rng.uniform(-0.012, 0.004), 0.042, grey, (rng.uniform(0.0, 0.008), rng.uniform(0.0, 0.008)), "runner")
                z += length + rng.uniform(0.004, 0.015)

    # ---- Kerb logs along each edge, on blocks so the deck drains under them.
    for side in (-1, 1):
        x = side * 2.16
        for z0, z1 in ((DECK_Z0 + 0.25, -0.35 + side * 0.4), (-0.2 + side * 0.4, DECK_Z1 - 0.2)):
            pole((x, deck_y(z0) + 0.125, z0), (x + rng.uniform(-0.03, 0.03), deck_y(z1) + 0.125, z1), 0.09, 0.075, bark, cut,
                 segments=9, wobble=0.012, name="kerb")
            blocks = max(2, int((z1 - z0) / 1.5) + 1)
            for i in range(blocks):
                bz = z0 + 0.25 + (z1 - z0 - 0.5) * i / (blocks - 1)
                board((x, deck_y(bz) + 0.02, bz), (1.0, 0.0, 0.0), down, 0.3, 0.13, 0.04, grey, name="kerb_block")

    # ---- Handrails: peeled poles, the posts set against the outer stringers.
    for side in (-1, 1):
        x = side * RAIL_X
        tops = []
        for z in POSTS:
            lean_x, lean_z = rng.uniform(-0.02, 0.02), rng.uniform(-0.02, 0.02)
            foot = (x, deck_y(z) - 0.5, z)
            head = (x + lean_x, deck_y(z) + 1.06, z + lean_z)
            pole(foot, head, 0.068, 0.056, grey, cut, segments=8, wobble=0.006, strip=rng.randrange(ROWS), name="post")
            tops.append(Vector(head))
        # The top rail, in three lengths lapped side by side over the posts.
        for (a, b), shift in (((0, 2), 0.0), ((2, 4), 0.07), ((4, 5), 0.0)):
            start = tops[a] + Vector((-side * (0.04 + shift), -0.04, -0.2))
            end = tops[b] + Vector((-side * (0.04 + shift), -0.04, 0.2))
            start.y, end.y = deck_y(start.z) + 1.02, deck_y(end.z) + 1.02
            pole(start, end, 0.047, 0.04, grey, cut, segments=8, wobble=0.015, strip=rng.randrange(ROWS), name="rail")
        # The middle rail on the posts' inner faces, in two lengths.
        for a, b, shift in ((0, 3, 0.0), (3, 5, 0.065)):
            za, zb = POSTS[a] - 0.18, POSTS[b] + 0.18
            inner = x - side * (0.1 + shift)
            pole((inner, deck_y(za) + 0.53, za), (inner, deck_y(zb) + 0.53, zb), 0.038, 0.032, grey, cut, segments=7, wobble=0.014,
                 strip=rng.randrange(ROWS), name="rail")
        # A brace across each end bay, on the outer faces.
        outer = x + side * 0.1
        for foot, head in ((0, 1), (5, 4)):
            pole((outer, deck_y(POSTS[foot]) + 0.1, POSTS[foot]), (outer, deck_y(POSTS[head]) + 0.92, POSTS[head]), 0.036, 0.03, grey, cut,
                 segments=7, wobble=0.008, strip=rng.randrange(ROWS), name="brace")

    # ---- What is solid.
    with P.collide("The deck: level slabs, each a little lower than the last"):
        slabs = 10
        run = (DECK_Z1 - DECK_Z0) / slabs
        for i in range(slabs):
            z0 = DECK_Z0 + run * i
            surface = deck_y(z0 + run / 2) + 0.025
            P.hit(-HALF_WIDTH - 0.05, HALF_WIDTH + 0.05, surface - 0.55, surface, z0, z0 + run, "wood")
    with P.collide("Rails: posts, and a top and a middle rail in each bay"):
        for side in (-1, 1):
            x = side * RAIL_X
            for z in POSTS:
                P.hit(x - 0.07, x + 0.07, deck_y(z) - 0.1, deck_y(z) + 1.06, z - 0.07, z + 0.07, "wood")
            for a, b in zip(POSTS, POSTS[1:]):
                level = deck_y((a + b) / 2)
                P.hit(x - 0.05, x + 0.05, level + 0.96, level + 1.07, a, b, "wood")
                P.hit(x - side * 0.1 - 0.04, x - side * 0.1 + 0.04, level + 0.48, level + 0.58, a, b, "wood")
    P.finish()


if __name__ == "__build__":
    build()
