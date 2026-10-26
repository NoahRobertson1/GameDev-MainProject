"""Builds the Karabiner 98k rifle held in first person, for export_model.py
to export (see the "k98k" entry in assets.json).

Made from code, part by part, to the real rifle's dimensions, then textured
by baking: each part has a procedural Cycles material (walnut with its
finish worn at the edges, blued steel worn bright on its edges, polished
bolt steel, grime in the corners), and Cycles bakes those into texture
atlases with the model's own ambient occlusion and its rounded edges (the
Bevel shader) in the normal maps. Set BAKE = False to skip baking and keep
the procedural materials (for quick preview renders).

Laid out in game coordinates in metres: y up, the barrel pointing along -Z,
the right-hand side +X. The origin is the top of the rear sight's notch
(level with its shoulders), and the tip of the front sight's blade sits on
the same line 0.5 m ahead, so the sights line up along -Z through the
origin: holding the origin in front of the eye with no rotation is aiming
down the sights.

Real dimensions: 1.11 m long, 0.6 m barrel, bore 32 mm below the sight
line, receiver ring 35.8 mm across, bolt 17.8 mm across, comb ~5 cm under
the sight line (where the cheek rests).

Three models come out of it:
  k98k         the rifle (objects "k98k_*")
  k98k_bolt    what turns and slides when the bolt is worked: the bolt body,
               its locking lugs and the handle ("bolt_*")
  k98k_sleeve  what only slides with it: the shroud with the safety, the
               cocking piece, the extractor and its collar ("sleeve_*")
They are laid out closed and locked; the game turns the bolt about the bore
axis (y = BORE) and slides both back along +Z.

Runs inside Blender with TEXTURES set to the folder holding the AmbientCG
downloads (assets_src/ambientcg).
"""

import math
import tempfile
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector

TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
BAKE = globals().get("BAKE", True)

BORE = -0.032          # Height of the bore axis (the sight line is y = 0)
MUZZLE = -0.52         # Front of the barrel
FRONT_SIGHT = -0.495   # 0.5 m sight radius
BUTT = 0.59            # Back of the butt plate (1.11 m overall)

WOOD_TILE = 0.30       # Metres of stock per repeat of the wood texture

# How the rifle is finished. Change these and rebuild it
# (python tools/asset_pipeline/pipeline.py build k98k) to try a different feel.
STOCK_SQUARENESS = 1.8       # 1 = rounded oval cross-sections; higher = flatter sides and tighter edges
WOOD_ROUGHNESS = (0.55, 0.82)  # Across the grain (0 = mirror, 1 = fully matte): old, dulled oil finish
WOOD_EDGE_ROUNDING = 0.0005  # Metres of rounding painted onto the wood's edges (in the normal map)
WOOD_DENTS = 0.6             # Strength of dents and dings in the wood
WOOD_UNEVENNESS = 0.25       # Hand-finished waviness of the wood's surface
BLUED_ROUGHNESS = 0.55       # Blued steel (barrel, receiver, bands)
BOLT_ROUGHNESS = 0.40        # Bright bolt steel
WORN_ROUGHNESS = 0.45        # Where the bluing is worn through to bare steel
STEEL_EDGE_ROUNDING = 0.00025  # Metres of rounding painted onto the steel's edges
STEEL_PITTING = 0.06         # Strength of the fine pitting in the steel's surface

# Texture atlas sizes (pixels) for each baked model part.
ATLASES = {"k98k_wood": 2048, "k98k_metal": 2048, "bolt_k98k": 1024, "sleeve_k98k": 1024}


# ================================================================== geometry

def to_blender(p):
    """Game (x, up, z towards the back) to Blender (x, -z, up)."""
    return Vector((p[0], -p[2], p[1]))


def to_game(v):
    return Vector((v.x, v.z, -v.y))


def link(name, bm, materials):
    mesh = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    for mat in materials:
        obj.data.materials.append(mat)
    return obj


def finish(obj, sharp_angle=35.0):
    """Smooth shading, with edges sharper than `sharp_angle` degrees kept crisp."""
    for polygon in obj.data.polygons:
        polygon.use_smooth = True
    obj.data.set_sharp_from_angle(angle=math.radians(sharp_angle))
    return obj


def apply_modifiers(obj):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(depsgraph))
    old = obj.data
    obj.modifiers.clear()
    obj.data = mesh
    bpy.data.meshes.remove(old)
    return obj


def bevel(obj, width, segments=2, angle=30.0):
    modifier = obj.modifiers.new("bevel", "BEVEL")
    modifier.width = width
    modifier.segments = segments
    modifier.limit_method = "ANGLE"
    modifier.angle_limit = math.radians(angle)
    modifier.miter_outer = "MITER_ARC"
    apply_modifiers(obj)
    return finish(obj)


def cut(obj, *cutters, union=False):
    """Boolean difference (or union) with each cutter, which is then deleted."""
    for cutter in cutters:
        modifier = obj.modifiers.new("cut", "BOOLEAN")
        modifier.operation = "UNION" if union else "DIFFERENCE"
        modifier.solver = "EXACT"
        modifier.object = cutter
        apply_modifiers(obj)
        bpy.data.objects.remove(cutter, do_unlink=True)
    return finish(obj)


def surface(obj, origin, direction):
    """Where a ray (game coordinates) first meets the object: (point, normal) or None."""
    bpy.context.view_layer.update()
    hit, location, normal, _ = obj.ray_cast(to_blender(origin), to_blender(direction))
    return (to_game(location), to_game(normal)) if hit else None


# ------------------------------------------------------------ interpolation

def pchip(xs, ys):
    """A smooth curve through the points that never overshoots them
    (monotone piecewise cubic, Fritsch-Carlson)."""
    n = len(xs)
    h = [xs[i + 1] - xs[i] for i in range(n - 1)]
    d = [(ys[i + 1] - ys[i]) / h[i] for i in range(n - 1)]
    m = [d[0]] + [0.0] * (n - 2) + [d[-1]]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def value(x):
        i = max(0, min(n - 2, next((k for k in range(n - 1) if x <= xs[k + 1]), n - 2)))
        t = (x - xs[i]) / h[i]
        t2, t3 = t * t, t * t * t
        return ((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h[i] * m[i]
                + (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * h[i] * m[i + 1])
    return value


def section_curve(sections):
    """A function z -> section, smoothly interpolating each field of the key sections."""
    zs = [s[0] for s in sections]
    fields = [pchip(zs, [s[k] for s in sections]) for k in range(1, len(sections[0]))]
    return lambda z: (z,) + tuple(f(z) for f in fields)


def smooth_path(points, steps):
    """Catmull-Rom curve through the points, `steps` pieces per span."""
    points = [Vector(p) for p in points]
    result = []
    for i in range(len(points) - 1):
        p0, p1, p2, p3 = points[max(i - 1, 0)], points[i], points[i + 1], points[min(i + 2, len(points) - 1)]
        for step in range(steps):
            t = step / steps
            result.append(0.5 * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                                 + (-p0 + 3 * p1 - 3 * p2 + p3) * t * t * t))
    result.append(points[-1])
    return result


# ------------------------------------------------------------ primitives

def section_point(section, angle):
    """A point on a cross-section (z, top, bottom, half_width, top_exponent,
    bottom_exponent[, centre_x]): superellipse halves, exponent 2 = ellipse,
    higher = squarer."""
    z, top, bottom, half_width, top_exponent, bottom_exponent = section[:6]
    centre_x = section[6] if len(section) > 6 else 0.0
    c, s = math.cos(angle), math.sin(angle)
    exponent = top_exponent if s >= 0.0 else bottom_exponent
    x = centre_x + half_width * math.copysign(abs(c) ** (2.0 / exponent), c)
    y = (top + bottom) * 0.5 + (top - bottom) * 0.5 * math.copysign(abs(s) ** (2.0 / exponent), s)
    return (x, y, z)


def loft(name, sections, mat, segments=48, caps=True):
    """A smooth solid through cross-sections given in order along z. The
    "grain" UV map runs u along the length (the wood grain: distance along
    the surface, so it does not stretch where the shape drops steeply) and
    v around."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("grain")
    rings, arcs, alongs = [], [], []
    previous = None
    for section in sections:
        points = [Vector(section_point(section, 2.0 * math.pi * i / segments)) for i in range(segments + 1)]
        rings.append([bm.verts.new(to_blender(p)) for p in points[:segments]])
        lengths = [0.0]
        for i in range(segments):
            lengths.append(lengths[-1] + (points[i + 1] - points[i]).length)
        arcs.append(lengths)
        alongs.append([section[0]] * (segments + 1) if previous is None else
                      [alongs[-1][i] + (points[i] - previous[i]).length for i in range(segments + 1)])
        previous = points
    for r in range(len(rings) - 1):
        a, b = rings[r], rings[r + 1]
        za, zb = alongs[r], alongs[r + 1]
        for i in range(segments):
            j = (i + 1) % segments
            face = bm.faces.new([a[i], a[j], b[j], b[i]])
            corners = ((za[i], arcs[r][i]), (za[i + 1], arcs[r][i + 1]), (zb[i + 1], arcs[r + 1][i + 1]), (zb[i], arcs[r + 1][i]))
            for loop, (along, around) in zip(face.loops, corners):
                loop[uv_layer].uv = (along / WOOD_TILE, around / WOOD_TILE)
    if caps:
        for ring, section in ((rings[0], sections[0]), (rings[-1], sections[-1])):
            centre_x = section[6] if len(section) > 6 else 0.0
            centre = bm.verts.new(to_blender((centre_x, (section[1] + section[2]) * 0.5, section[0])))
            for i in range(segments):
                face = bm.faces.new([centre, ring[i], ring[(i + 1) % segments]])
                for loop in face.loops:
                    loop[uv_layer].uv = (loop.vert.co.x / WOOD_TILE, loop.vert.co.z / WOOD_TILE)
    return finish(link(name, bm, [mat]), 50.0)


def lathe(name, profile, mats, origin=(0.0, BORE, 0.0), axis=(0.0, 0.0, 1.0), segments=40, segment_mats=None, start_angle=0.0):
    """A solid of revolution: `profile` is (distance along the axis, radius)
    points; a radius of 0 closes the solid on the axis. `segment_mats` picks
    a material (index into `mats`) for each span of the profile."""
    a = Vector(axis).normalized()
    helper = Vector((0.0, 1.0, 0.0)) if abs(a.y) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = helper.cross(a).normalized()
    v = a.cross(u)
    o = Vector(origin)
    bm = bmesh.new()
    rings = []
    for along, radius in profile:
        if radius <= 0.0:
            rings.append([bm.verts.new(to_blender(o + a * along))])
        else:
            rings.append([bm.verts.new(to_blender(o + a * along + radius * (math.cos(t) * u + math.sin(t) * v)))
                          for t in (start_angle + 2.0 * math.pi * k / segments for k in range(segments))])
    for r in range(len(rings) - 1):
        p, q = rings[r], rings[r + 1]
        faces = []
        for k in range(segments):
            m = (k + 1) % segments
            if len(p) == 1 and len(q) == 1:
                continue
            if len(p) == 1:
                faces.append(bm.faces.new([p[0], q[m], q[k]]))
            elif len(q) == 1:
                faces.append(bm.faces.new([p[k], p[m], q[0]]))
            else:
                faces.append(bm.faces.new([p[k], p[m], q[m], q[k]]))
        for face in faces:
            face.material_index = segment_mats[r] if segment_mats else 0
    return finish(link(name, bm, mats))


def prism(name, outline, plane, low, high, mat, bevel_width=0.0, bevel_segments=2):
    """An outline extruded between `low` and `high`: plane "xy" (extruded
    along z), "zy" (side view, along x) or "xz" (top view, along y)."""
    def point(p, depth):
        if plane == "xy":
            return (p[0], p[1], depth)
        if plane == "zy":
            return (depth, p[1], p[0])
        return (p[0], depth, p[1])

    bm = bmesh.new()
    bottom = [bm.verts.new(to_blender(point(p, low))) for p in outline]
    top = [bm.verts.new(to_blender(point(p, high))) for p in outline]
    bm.faces.new(bottom)
    bm.faces.new(list(reversed(top)))
    n = len(outline)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([bottom[i], bottom[j], top[j], top[i]])
    obj = link(name, bm, [mat])
    if bevel_width > 0.0:
        return bevel(obj, bevel_width, bevel_segments)
    return finish(obj)


def hexahedron(name, corners, mat, bevel_width=0.0, bevel_segments=2):
    """Eight corners (game coordinates): the four of the bottom face, then the four above them."""
    bm = bmesh.new()
    v = [bm.verts.new(to_blender(c)) for c in corners]
    for face in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        bm.faces.new([v[i] for i in face])
    obj = link(name, bm, [mat])
    if bevel_width > 0.0:
        return bevel(obj, bevel_width, bevel_segments)
    return finish(obj)


def oriented_box(name, centre, axes, half, mat):
    """A box around `centre` with its edges along `axes` (three directions), `half` its half sizes."""
    c = Vector(centre)
    a = [Vector(axis).normalized() for axis in axes]
    corners = [tuple(c + a[0] * sx * half[0] + a[1] * sy * half[1] + a[2] * sz * half[2])
               for sy in (-1.0, 1.0) for sx, sz in ((-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0))]
    return hexahedron(name, corners, mat)


def box(name, x0, x1, y0, y1, z0, z1, mat, bevel_width=0.0, bevel_segments=2):
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1),
               (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]
    return hexahedron(name, corners, mat, bevel_width, bevel_segments)


def rounded(points, radius, steps=6):
    """The polygon with each corner filleted (radius per corner or one for all)."""
    n = len(points)
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * n
    result = []
    for i in range(n):
        p = Vector(points[i])
        r = radii[i]
        if r <= 0.0:
            result.append(tuple(p))
            continue
        a = (Vector(points[i - 1]) - p).normalized()
        b = (Vector(points[(i + 1) % n]) - p).normalized()
        half = math.acos(max(-1.0, min(1.0, a.dot(b)))) * 0.5
        if half < 1e-3 or half > math.pi / 2 - 1e-3:
            result.append(tuple(p))
            continue
        offset = r / math.tan(half)
        start, end = p + a * offset, p + b * offset
        centre = p + (a + b).normalized() * (r / math.sin(half))
        a0 = math.atan2(*(start - centre).yx)
        a1 = math.atan2(*(end - centre).yx)
        delta = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        for k in range(steps + 1):
            t = a0 + delta * k / steps
            result.append((centre.x + r * math.cos(t), centre.y + r * math.sin(t)))
    return result


def stadium(cx, cy, length, height, steps=10):
    """A slot outline: a rectangle with round ends, `length` along the first axis."""
    r = height * 0.5
    half = length * 0.5 - r
    points = []
    for k in range(steps + 1):
        t = -math.pi / 2 + math.pi * k / steps
        points.append((cx + half + r * math.cos(t), cy + r * math.sin(t)))
    for k in range(steps + 1):
        t = math.pi / 2 + math.pi * k / steps
        points.append((cx - half + r * math.cos(t), cy + r * math.sin(t)))
    return points


def circle(cx, cy, r, steps=24):
    return [(cx + r * math.cos(2 * math.pi * k / steps), cy + r * math.sin(2 * math.pi * k / steps)) for k in range(steps)]


def sweep(name, path, profile, mat, scales=None, up=(1.0, 0.0, 0.0)):
    """A solid swept along a path (game coordinates): `profile` is a closed 2D
    outline (side, up) or a radius for a round section; `scales` sizes it at
    each point. Frames are carried along the path without twisting, starting
    with `up`'s direction across it."""
    points = [Vector(p) for p in path]
    if not isinstance(profile, list):
        profile = circle(0.0, 0.0, profile, 20)
    scales = scales or [1.0] * len(points)
    bm = bmesh.new()
    rings = []
    normal = None
    tangent_prev = None
    for i, p in enumerate(points):
        tangent = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        if normal is None:
            normal = Vector(up) - tangent * tangent.dot(Vector(up))
            normal.normalize()
        else:
            rotation = tangent_prev.rotation_difference(tangent)
            normal = rotation @ normal
            normal = (normal - tangent * tangent.dot(normal)).normalized()
        side = tangent.cross(normal)
        tangent_prev = tangent
        s = scales[i]
        sx, sy = (s, s) if not isinstance(s, tuple) else s
        rings.append([bm.verts.new(to_blender(p + side * (q[0] * sx) + normal * (q[1] * sy))) for q in profile])
    n = len(profile)
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            m = (k + 1) % n
            bm.faces.new([a[k], a[m], b[m], b[k]])
    for ring in (rings[0], rings[-1]):
        centre = bm.verts.new(sum((v.co for v in ring), Vector()) / n)
        for k in range(n):
            bm.faces.new([centre, ring[k], ring[(k + 1) % n]])
    return finish(link(name, bm, [mat]))


# ================================================================== materials
#
# Each source material ends in four reroute nodes, OUT_color, OUT_roughness,
# OUT_metallic and OUT_normal, wired into its Principled BSDF; baking wires
# each in turn into an emission shader instead.

class Graph:
    def __init__(self, mat):
        self.nodes = mat.node_tree.nodes
        self.links = mat.node_tree.links

    def node(self, kind, inputs=None, **attributes):
        node = self.nodes.new(kind)
        for key, value in attributes.items():
            setattr(node, key, value)
        for key, value in (inputs or {}).items():
            self.set(self.socket(node.inputs, key), value)
        return node

    @staticmethod
    def socket(sockets, key):
        if isinstance(key, int):
            return sockets[key]
        return next((s for s in sockets if s.identifier == key and s.enabled), None) or sockets[key]

    def set(self, socket, value):
        if isinstance(value, bpy.types.NodeSocket):
            self.links.new(value, socket)
        elif isinstance(value, (tuple, list)) and len(value) == 3 and socket.type == "RGBA":
            socket.default_value = (*value, 1.0)
        else:
            socket.default_value = value

    def math(self, operation, a, b=0.0, clamp=False):
        return self.node("ShaderNodeMath", {0: a, 1: b}, operation=operation, use_clamp=clamp).outputs[0]

    def remap(self, value, from_min, from_max, to_min=0.0, to_max=1.0):
        return self.node("ShaderNodeMapRange", {"Value": value, "From Min": from_min, "From Max": from_max,
                                                "To Min": to_min, "To Max": to_max}).outputs["Result"]

    def mix_color(self, factor, a, b):
        node = self.node("ShaderNodeMix", {"Factor_Float": factor, "A_Color": a, "B_Color": b}, data_type="RGBA", clamp_factor=True)
        return self.socket(node.outputs, "Result_Color")

    def mix_float(self, factor, a, b):
        node = self.node("ShaderNodeMix", {"Factor_Float": factor, "A_Float": a, "B_Float": b}, data_type="FLOAT", clamp_factor=True)
        return self.socket(node.outputs, "Result_Float")

    def coordinates(self, scale=(1.0, 1.0, 1.0)):
        texcoord = self.node("ShaderNodeTexCoord")
        if scale == (1.0, 1.0, 1.0):
            return texcoord.outputs["Object"]
        return self.node("ShaderNodeMapping", {"Vector": texcoord.outputs["Object"], "Scale": scale}).outputs["Vector"]

    def noise(self, scale, detail=2.0, vector=None, roughness=0.5):
        inputs = {"Scale": scale, "Detail": detail, "Roughness": roughness}
        if vector is not None:
            inputs["Vector"] = vector
        return self.node("ShaderNodeTexNoise", inputs).outputs["Fac"]

    def edges(self, radius, gain):
        """1 on sharp edges and corners, 0 on flat or gently curved surfaces."""
        bevelled = self.node("ShaderNodeBevel", {"Radius": radius}, samples=8).outputs["Normal"]
        geometry = self.node("ShaderNodeNewGeometry").outputs["Normal"]
        dot = self.node("ShaderNodeVectorMath", {0: bevelled, 1: geometry}, operation="DOT_PRODUCT").outputs["Value"]
        return self.math("MULTIPLY", self.math("SUBTRACT", 1.0, dot), gain, clamp=True)

    def crevices(self, distance):
        """1 deep in corners and gaps between parts, 0 in the open."""
        ao = self.node("ShaderNodeAmbientOcclusion", {"Distance": distance}, samples=16).outputs["AO"]
        return self.math("SUBTRACT", 1.0, ao, clamp=True)

    def value(self, value):
        """A socket giving this value (sockets pass through)."""
        if isinstance(value, bpy.types.NodeSocket):
            return value
        if isinstance(value, (tuple, list)):
            node = self.node("ShaderNodeRGB")
            node.outputs[0].default_value = (*value, 1.0)
            return node.outputs[0]
        node = self.node("ShaderNodeValue")
        node.outputs[0].default_value = value
        return node.outputs[0]

    def finish(self, color, roughness, metallic, normal):
        bsdf = next(n for n in self.nodes if n.type == "BSDF_PRINCIPLED")
        output = next(n for n in self.nodes if n.type == "OUTPUT_MATERIAL")
        for key, value in (("color", color), ("roughness", roughness), ("metallic", metallic), ("normal", normal)):
            reroute = self.node("NodeReroute", name=f"OUT_{key}")
            self.links.new(self.value(value), reroute.inputs[0])
            socket = {"color": "Base Color", "roughness": "Roughness", "metallic": "Metallic", "normal": "Normal"}[key]
            self.links.new(reroute.outputs[0], bsdf.inputs[socket])
        self.links.new(bsdf.outputs[0], output.inputs["Surface"])


def new_material(name):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    return mat, Graph(mat)


def wood_image(g, suffix, uv, non_colour):
    image = bpy.data.images.load(str(TEXTURES / "Wood027" / f"Wood027_2K-JPG_{suffix}.jpg"), check_existing=True)
    if non_colour:
        image.colorspace_settings.name = "Non-Color"
    return g.node("ShaderNodeTexImage", {"Vector": uv}, image=image)


def walnut_material():
    """Oiled walnut: the wood texture along the grain, varied in tone, its
    finish worn lighter on the edges, darker with grime in the corners, and
    a few dents."""
    mat, g = new_material("walnut")
    uv = g.node("ShaderNodeUVMap", uv_map="grain").outputs["UV"]
    # A second, shifted copy of the texture blended in patches hides its repeats.
    shifted = g.node("ShaderNodeMapping", {"Vector": uv, "Location": (0.43, 0.27, 0.0)}).outputs["Vector"]
    patches = g.remap(g.noise(3.0, 2.0), 0.4, 0.6)
    colour = g.mix_color(patches, wood_image(g, "Color", uv, False).outputs["Color"],
                         wood_image(g, "Color", shifted, False).outputs["Color"])
    # A little lighter and browner than the texture: a medium walnut.
    colour = g.node("ShaderNodeHueSaturation", {"Color": colour, "Value": 1.15, "Saturation": 0.88}).outputs["Color"]
    rough_texture = g.mix_float(patches, wood_image(g, "Roughness", uv, True).outputs["Color"],
                                wood_image(g, "Roughness", shifted, True).outputs["Color"])

    tone = g.remap(g.noise(1.5, 1.0), 0.3, 0.7)
    colour = g.mix_color(g.math("MULTIPLY", tone, 0.35), colour,
                         g.node("ShaderNodeHueSaturation", {"Color": colour, "Value": 0.7, "Saturation": 1.1}).outputs["Color"])

    worn = g.math("MULTIPLY", g.edges(0.002, 9.0), g.remap(g.noise(60.0, 3.0), 0.35, 0.65), clamp=True)
    lighter = g.node("ShaderNodeHueSaturation", {"Color": colour, "Value": 1.5, "Saturation": 0.8}).outputs["Color"]
    colour = g.mix_color(g.math("MULTIPLY", worn, 0.6), colour, lighter)
    grime = g.remap(g.crevices(0.012), 0.15, 0.75)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.65), colour, (0.035, 0.022, 0.014))

    roughness = g.remap(rough_texture, 0.0, 1.0, *WOOD_ROUGHNESS)
    roughness = g.mix_float(worn, roughness, 0.85)
    roughness = g.mix_float(grime, roughness, 0.9)

    normal = g.node("ShaderNodeNormalMap", {"Color": wood_image(g, "NormalGL", uv, True).outputs["Color"], "Strength": 0.7},
                    uv_map="grain").outputs["Normal"]
    normal = g.node("ShaderNodeBevel", {"Radius": WOOD_EDGE_ROUNDING, "Normal": normal}, samples=8).outputs["Normal"]
    uneven = g.noise(22.0, 3.0)
    normal = g.node("ShaderNodeBump", {"Height": uneven, "Strength": WOOD_UNEVENNESS, "Distance": 0.0015,
                                       "Normal": normal}).outputs["Normal"]
    dents = g.remap(g.noise(90.0, 2.0), 0.62, 0.72, 0.0, -1.0)
    normal = g.node("ShaderNodeBump", {"Height": dents, "Strength": WOOD_DENTS, "Distance": 0.0004, "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, 0.0, normal)
    return mat


def steel_material(name, base, variation, roughness_base, wear_amount, bevel_radius):
    """Steel: `base` colour (linear) varying towards `variation` in patches,
    worn bright on its edges (`wear_amount`), fine scratches along the
    rifle, grime in the corners."""
    mat, g = new_material(name)
    colour = g.mix_color(g.remap(g.noise(5.0, 3.0), 0.25, 0.75, 0.0, 0.7), base, variation)

    worn = g.math("MULTIPLY", g.edges(0.0012, 11.0), g.remap(g.noise(70.0, 5.0), 0.35, 0.7, 0.0, 1.4), clamp=True)
    worn = g.math("MULTIPLY", g.remap(worn, 0.25, 0.75), wear_amount, clamp=True)
    colour = g.mix_color(worn, colour, (0.48, 0.48, 0.49))

    # Fine scratches running along the rifle (Blender's Y axis).
    scratches = g.remap(g.noise(1.0, 3.0, g.coordinates((900.0, 12.0, 900.0))), 0.68, 0.78)
    roughness = g.remap(g.noise(30.0, 3.0), 0.3, 0.7, roughness_base - 0.06, roughness_base + 0.08)
    roughness = g.mix_float(g.math("MULTIPLY", scratches, 0.5), roughness, roughness_base - 0.12)
    roughness = g.mix_float(worn, roughness, WORN_ROUGHNESS)

    grime = g.remap(g.crevices(0.006), 0.2, 0.8)
    colour = g.mix_color(g.math("MULTIPLY", grime, 0.8), colour, (0.022, 0.018, 0.014))
    roughness = g.mix_float(grime, roughness, 0.75)
    metallic = g.math("SUBTRACT", 1.0, g.math("MULTIPLY", grime, 0.8))

    normal = g.node("ShaderNodeBevel", {"Radius": bevel_radius}, samples=8).outputs["Normal"]
    pitting = g.noise(2500.0, 2.0)
    normal = g.node("ShaderNodeBump", {"Height": g.math("ADD", pitting, g.math("MULTIPLY", scratches, -0.6)), "Strength": STEEL_PITTING,
                                       "Distance": 0.0002, "Normal": normal}).outputs["Normal"]
    g.finish(colour, roughness, metallic, normal)
    return mat


def bore_material():
    mat, g = new_material("bore")
    g.finish((0.008, 0.008, 0.008), 0.6, 0.0, g.node("ShaderNodeNewGeometry").outputs["Normal"])
    return mat


# ================================================================== the rifle

def squarer(exponent):
    """A cross-section exponent made flatter-sided by STOCK_SQUARENESS (2 stays an ellipse)."""
    return 2.0 + (exponent - 2.0) * STOCK_SQUARENESS


STOCK = section_curve([s[:4] + (squarer(s[4]), squarer(s[5])) for s in [
    # z,      top,           bottom,         half width, top/bottom exponents
    (-0.458, BORE + 0.0010, BORE - 0.0282, 0.0148, 6.0, 2.4),
    (-0.400, BORE + 0.0012, BORE - 0.0302, 0.0156, 6.0, 2.5),
    (-0.300, BORE + 0.0015, BORE - 0.0332, 0.0163, 6.0, 2.6),
    (-0.200, BORE + 0.0018, BORE - 0.0362, 0.0170, 6.0, 2.7),
    (-0.100, BORE + 0.0020, BORE - 0.0400, 0.0178, 6.0, 2.8),
    (-0.020, BORE + 0.0020, BORE - 0.0450, 0.0188, 6.0, 3.0),
    (0.035, BORE + 0.0020, BORE - 0.0640, 0.0198, 6.0, 3.4),
    (0.075, BORE + 0.0010, BORE - 0.0790, 0.0204, 6.0, 3.6),
    (0.110, BORE - 0.0010, BORE - 0.0800, 0.0205, 6.0, 3.6),
    (0.215, BORE - 0.0010, BORE - 0.0805, 0.0205, 6.0, 3.4),
    (0.222, BORE - 0.0040, BORE - 0.0808, 0.0204, 5.0, 3.3),
    (0.234, -0.0472, BORE - 0.0815, 0.0200, 3.2, 3.2),       # Behind the receiver, down to the tang
    (0.260, -0.0476, -0.1128, 0.0194, 2.8, 3.0),
    (0.288, -0.0478, -0.1118, 0.0185, 2.6, 2.6),
    (0.307, -0.0478, -0.1090, 0.0177, 2.5, 2.4),             # The wrist, narrowest
    (0.332, -0.0476, -0.1210, 0.0177, 2.5, 2.4),
    (0.350, -0.0478, -0.1420, 0.0181, 2.6, 2.4),
    (0.370, -0.0484, -0.1580, 0.0186, 2.6, 2.5),             # Semi-pistol grip
    (0.392, -0.0494, -0.1635, 0.0192, 2.8, 2.7),
    (0.415, -0.0506, -0.1650, 0.0197, 2.9, 2.8),
    (0.450, -0.0525, -0.1712, 0.0203, 3.0, 3.0),
    (0.520, -0.0570, -0.1852, 0.0211, 3.0, 3.0),
    (0.584, -0.0622, -0.1975, 0.0216, 3.0, 3.0),
]])


def stock_rings(z0, z1, step):
    count = max(2, int(round((z1 - z0) / step)))
    return [STOCK(z0 + (z1 - z0) * i / count) for i in range(count + 1)]


def grow(section, amount, top_amount=None):
    """The section made bigger all round (for bands and caps around the stock)."""
    z, top, bottom, hw, et, eb = section[:6]
    return (z, top + (amount if top_amount is None else top_amount), bottom - amount, hw + amount, et, eb)


def build_stock(walnut, blued, bore):
    sections = stock_rings(-0.458, 0.0, 0.006) + stock_rings(0.0, 0.40, 0.003)[1:] + stock_rings(0.40, 0.584, 0.005)[1:]
    stock = loft("k98k_stock", sections, walnut, segments=56)

    cutters = []
    # Relief for the bolt knob on the right, behind the receiver.
    knob = lathe("cutter_knob", [(-0.017, 0.0), (-0.012, 0.0095), (0.0, 0.0125), (0.012, 0.0095), (0.017, 0.0)],
                 [walnut], origin=(0.0316, BORE - 0.0344, 0.2301), segments=24)
    cutters.append(knob)
    # The sling slot through the butt.
    slot = prism("cutter_slot", stadium(0.475, -0.128, 0.034, 0.0095), "zy", -0.05, 0.05, blued)
    cutters.append(slot)
    cut(stock, *cutters)

    # Its steel lining, with a rim on each side.
    lining = stadium(0.475, -0.128, 0.034, 0.0095, 12)
    inner = stadium(0.475, -0.128, 0.0328, 0.0083, 12)
    parts = [ring_prism("k98k_slot_lining", lining, inner, "zy", -0.0215, 0.0215, blued)]
    for side in (-1.0, 1.0):
        hit = surface(stock, (side * 0.05, -0.128 + 0.0105, 0.475), (-side, 0.0, 0.0))  # Just above the slot
        x = hit[0].x
        parts.append(bevel(ring_prism(f"k98k_slot_rim_{'l' if side < 0 else 'r'}", stadium(0.475, -0.128, 0.041, 0.0155, 12),
                                      lining, "zy", x - 0.0005, x + 0.0004, blued), 0.0003, 1))

    # The bolt disassembly disc set into the right of the butt.
    hit = surface(stock, (0.05, -0.104, 0.405), (-1.0, 0.0, 0.0))
    point, normal = hit
    recess = lathe("cutter_disc", [(-0.002, 0.0), (-0.002, 0.0137), (0.003, 0.0137), (0.003, 0.0)], [walnut],
                   origin=point, axis=normal, segments=40)
    hole = lathe("cutter_disc_hole", [(-0.012, 0.0), (-0.012, 0.0036), (0.003, 0.0036), (0.003, 0.0)], [bore],
                 origin=point, axis=normal, segments=20)
    cut(stock, recess, hole)
    parts.append(lathe("k98k_disc", [(-0.0012, 0.0036), (-0.0012, 0.0134), (0.0001, 0.0134), (0.0003, 0.0128),
                                     (0.0003, 0.0044), (0.0001, 0.0036), (-0.0012, 0.0036)], [blued],
                       origin=point, axis=normal, segments=48))

    # Cross bolts through the stock behind the recoil lug and the magazine,
    # a slotted head on the left and a round nut on the right.
    for z, y in ((0.040, BORE - 0.046), (0.207, BORE - 0.052)):
        for side in (-1.0, 1.0):
            point, normal = surface(stock, (side * 0.05, y, z), (-side, 0.0, 0.0))
            head = lathe(f"k98k_crossbolt_{z:.3f}_{side:+.0f}",
                         [(-0.0015, 0.0), (-0.0015, 0.0066), (0.0002, 0.0066), (0.0004, 0.0060),
                          (0.0004, 0.0047), (0.0010, 0.0044), (0.0014, 0.0030), (0.0016, 0.0)],
                         [blued], origin=point, axis=normal, segments=32)
            if side < 0:
                angle = (z * 997.0) % math.pi  # Screws are turned home at any angle
                along = Vector((0.0, math.cos(angle), math.sin(angle)))
                along = (along - normal * along.dot(normal)).normalized()
                cut(head, oriented_box("cutter_screw_slot", point + normal * 0.0016, (along, normal, normal.cross(along)),
                                       (0.006, 0.0008, 0.0004), blued))
            parts.append(head)
    return stock, parts


def ring_prism(name, outer, inner, plane, low, high, mat):
    """The space between two outlines (same point count), extruded like prism()."""
    def point(p, depth):
        if plane == "xy":
            return (p[0], p[1], depth)
        if plane == "zy":
            return (depth, p[1], p[0])
        return (p[0], depth, p[1])

    bm = bmesh.new()
    n = len(outer)
    ol = [bm.verts.new(to_blender(point(p, low))) for p in outer]
    oh = [bm.verts.new(to_blender(point(p, high))) for p in outer]
    il = [bm.verts.new(to_blender(point(p, low))) for p in inner]
    ih = [bm.verts.new(to_blender(point(p, high))) for p in inner]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([ol[i], ol[j], oh[j], oh[i]])
        bm.faces.new([il[j], il[i], ih[i], ih[j]])
        bm.faces.new([ol[j], ol[i], il[i], il[j]])
        bm.faces.new([oh[i], oh[j], ih[j], ih[i]])
    return finish(link(name, bm, [mat]))


def build_barrel(blued, bore):
    # The barrel's outside from the muzzle crown back into the receiver ring,
    # with steps where bands and sights sit; the bore inside is dark.
    profile = [(MUZZLE + 0.030, 0.0), (MUZZLE + 0.030, 0.0040), (MUZZLE + 0.0006, 0.0040), (MUZZLE, 0.0047),
               (MUZZLE, 0.0066), (MUZZLE + 0.0004, 0.0071), (MUZZLE + 0.0012, 0.0073),
               (-0.420, 0.0078), (-0.300, 0.0083), (-0.236, 0.0086), (-0.234, 0.0093), (-0.090, 0.0105),
               (-0.088, 0.0117), (0.018, 0.0125), (0.0195, 0.0132), (0.021, 0.0140), (0.056, 0.0142), (0.056, 0.0)]
    segment_mats = [1, 1, 1] + [0] * (len(profile) - 4)
    barrel = lathe("k98k_barrel", profile, [blued, bore], segments=48, segment_mats=segment_mats)

    parts = [barrel]
    # Front sight: a base around the muzzle, the inverted-V blade on its
    # dovetail, and the hood over it (open at the front and back).
    base = [(MUZZLE + 0.004, BORE + 0.0120, BORE - 0.0098, 0.0098, 4.0, 2.0),
            (MUZZLE + 0.0048, BORE + 0.0128, BORE - 0.0106, 0.0106, 4.0, 2.0),
            (MUZZLE + 0.0332, BORE + 0.0128, BORE - 0.0106, 0.0106, 4.0, 2.0),
            (MUZZLE + 0.034, BORE + 0.0120, BORE - 0.0098, 0.0098, 4.0, 2.0)]
    parts.append(loft("k98k_front_sight_base", base, blued, 40))
    parts.append(box("k98k_front_sight_dovetail", -0.0045, 0.0045, BORE + 0.0122, BORE + 0.0158,
                     FRONT_SIGHT - 0.006, FRONT_SIGHT + 0.006, blued, 0.0004))
    blade = [(-0.0013, BORE + 0.015), (0.0013, BORE + 0.015), (0.0002, -0.0002), (0.0, 0.0), (-0.0002, -0.0002)]
    parts.append(prism("k98k_front_sight_blade", blade, "xy", FRONT_SIGHT - 0.0018, FRONT_SIGHT + 0.0018, blued, 0.00015, 1))
    def arch(half_width, half_height, angles):
        # Flat-sided with a rounded top, like the sheet-steel hood.
        return [(half_width * math.copysign(abs(math.cos(t)) ** (2.0 / 3.0), math.cos(t)),
                 BORE + 0.0225 + half_height * math.copysign(abs(math.sin(t)) ** (2.0 / 2.4), math.sin(t)))
                for t in (math.radians(a) for a in angles)]
    hood_outer = arch(0.0090, 0.0148, range(-40, 221, 6))
    hood_inner = arch(0.0081, 0.0139, range(220, -41, -6))
    parts.append(prism("k98k_front_sight_hood", hood_outer + hood_inner, "xy", MUZZLE + 0.003, MUZZLE + 0.033, blued, 0.0003, 2))

    # Rear sight: the base on the barrel with ears holding the leaf's hinge,
    # the leaf with its range lines, the slider, and the notched plate at the
    # back of the leaf. The middle of the notch's top is the origin.
    base = [(-0.0870, BORE + 0.0150, BORE - 0.0118, 0.0118, 5.0, 2.0),
            (-0.0860, BORE + 0.0178, BORE - 0.0128, 0.0128, 5.0, 2.0),
            (0.0150, BORE + 0.0205, BORE - 0.0128, 0.0128, 5.0, 2.0),
            (0.0165, BORE + 0.0190, BORE - 0.0118, 0.0118, 5.0, 2.0)]
    parts.append(loft("k98k_rear_sight_base", base, blued, 40))
    for side in (-1.0, 1.0):
        parts.append(box(f"k98k_rear_sight_ear_{side:+.0f}", side * 0.0071, side * 0.0099, BORE + 0.015, -0.0095,
                         -0.0855, -0.0715, blued, 0.0006))
    parts.append(lathe("k98k_rear_sight_pin", [(-0.0103, 0.0), (-0.0103, 0.0016), (0.0103, 0.0016), (0.0103, 0.0)], [blued],
                       origin=(0.0, -0.0118, -0.078), axis=(1.0, 0.0, 0.0), segments=16))
    leaf = hexahedron("k98k_rear_sight_leaf", [(-0.0068, -0.0130, -0.081), (0.0068, -0.0130, -0.081), (0.0068, -0.0106, -0.0005),
                                               (-0.0068, -0.0106, -0.0005),
                                               (-0.0068, -0.0106, -0.081), (0.0068, -0.0106, -0.081), (0.0068, -0.0082, -0.0005),
                                               (-0.0068, -0.0082, -0.0005)], blued)
    marks = []
    for k in range(13):
        z = -0.066 + k * 0.005
        y = -0.0106 + (z + 0.081) / 0.0805 * 0.0024
        long_mark = k % 2 == 0
        marks.append(box("cutter_mark", -0.0060, -0.0060 + (0.0045 if long_mark else 0.0028), y - 0.0003, y + 0.001,
                         z - 0.00018, z + 0.00018, blued))
    cut(leaf, *marks)
    parts.append(bevel(leaf, 0.0003, 1))
    slider = box("k98k_rear_sight_slider", -0.0084, 0.0084, -0.0146, -0.0068, -0.061, -0.046, blued, 0.0006)
    parts.append(slider)
    for side in (-1.0, 1.0):
        parts.append(lathe(f"k98k_rear_sight_button_{side:+.0f}",
                           [(0.0, 0.0), (0.0, 0.0024), (0.0022, 0.0024), (0.0028, 0.0018), (0.0029, 0.0)], [blued],
                           origin=(side * 0.0083, -0.0108, -0.0535), axis=(side, 0.0, 0.0), segments=20))
    notch = rounded([(-0.0092, -0.0118), (0.0092, -0.0118), (0.0092, -0.0012), (0.0088, 0.0), (0.0019, 0.0),
                     (0.0, -0.0026), (-0.0019, 0.0), (-0.0088, 0.0), (-0.0092, -0.0012)],
                    [0.0, 0.0, 0.0, 0.0, 0.0, 0.00035, 0.0, 0.0, 0.0], 4)
    parts.append(prism("k98k_rear_sight_notch", notch, "xy", -0.0025, 0.0007, blued, 0.0002, 1))
    return parts


def build_bands(walnut, blued):
    parts = []
    # Upper handguard over the barrel, from the rear sight to the lower band.
    keys = [-0.2365, -0.2350, -0.2320, -0.20, -0.15, -0.10, -0.0915, -0.0890, -0.0880]
    tops = [0.0110, 0.0128, 0.0140, 0.0143, 0.0147, 0.0152, 0.0153, 0.0145, 0.0128]
    shrink = [0.0026, 0.0012, 0.0003, 0.0003, 0.0003, 0.0003, 0.0003, 0.0010, 0.0024]
    sections = []
    for z, top, s in zip(keys, tops, shrink):
        stock = STOCK(z)
        sections.append((z, BORE + top, stock[1] - 0.0012, stock[3] - s, squarer(2.3), 10.0))
    parts.append(loft("k98k_handguard", sections, walnut, 48))

    # Lower band around handguard and stock, with the sling bar on its left.
    sections = []
    for z, inset in ((-0.2262, 0.0006), (-0.2256, 0.0), (-0.2124, 0.0), (-0.2118, 0.0006)):
        stock = STOCK(z)
        sections.append((z, BORE + 0.0153 + 0.0011 - inset, stock[2] - 0.0011 + inset, stock[3] + 0.0011 - inset, squarer(2.3), stock[5]))
    parts.append(loft("k98k_lower_band", sections, blued, 48))
    stock = STOCK(-0.219)
    x = -stock[3] - 0.001
    bar = smooth_path([(x + 0.002, BORE - 0.006, -0.219), (x - 0.006, BORE - 0.008, -0.219), (x - 0.007, BORE - 0.016, -0.219),
                       (x - 0.006, BORE - 0.024, -0.219), (x + 0.002, BORE - 0.026, -0.219)], 5)
    parts.append(sweep("k98k_sling_bar", bar, rounded([(-0.0011, -0.0025), (0.0011, -0.0025), (0.0011, 0.0025), (-0.0011, 0.0025)],
                                                      0.0008, 3), blued, up=(0.0, 0.0, 1.0)))
    # Band spring, ahead of the band on the right.
    stock = STOCK(-0.232)
    parts.append(box("k98k_band_spring", stock[3] - 0.0012, stock[3] + 0.0007, BORE - 0.016, BORE - 0.010, -0.2405, -0.2262,
                     blued, 0.0005))

    # Nose cap: a ring around the barrel over a cap on the end of the stock,
    # with the bayonet bar below and the cleaning rod's head between them.
    parts.append(lathe("k98k_nose_cap_ring", [(-0.4625, 0.0), (-0.4625, 0.0092), (-0.4618, 0.0099), (-0.4126, 0.0099),
                                              (-0.412, 0.0092), (-0.412, 0.0)], [blued], segments=40))
    sections = []
    for z, inset in ((-0.4625, 0.0008), (-0.4615, 0.0), (-0.4130, 0.0), (-0.4120, 0.0007)):
        stock = STOCK(max(z, -0.458))
        sections.append((z, BORE + 0.0035 - inset, stock[2] - 0.0014 + inset, stock[3] + 0.0013 - inset, 4.0, 2.5))
    parts.append(loft("k98k_nose_cap", sections, blued, 48))
    lug = rounded([(-0.4665, BORE - 0.0280), (-0.4200, BORE - 0.0280), (-0.4180, BORE - 0.0310), (-0.4665, BORE - 0.0360)],
                  [0.0015, 0.001, 0.001, 0.002], 4)
    parts.append(prism("k98k_bayonet_bar", lug, "zy", -0.0042, 0.0042, blued, 0.0006))
    parts.append(lathe("k98k_cleaning_rod", [(-0.4745, 0.0), (-0.4745, 0.0032), (-0.4738, 0.0042), (-0.4648, 0.0042),
                                             (-0.4640, 0.0031), (-0.455, 0.0031), (-0.455, 0.0)], [blued],
                       origin=(0.0, BORE - 0.0168, 0.0), segments=24))
    return parts


def build_receiver(blued, bore):
    parts = []
    parts.append(lathe("k98k_receiver_ring", [(0.0545, 0.0), (0.0545, 0.0170), (0.0553, 0.0179), (0.1062, 0.0179),
                                              (0.1070, 0.0171), (0.1070, 0.0)], [blued], segments=56))

    # Between the ring and the bridge the top is open: the left wall stands
    # higher than the right; below the bolt is the magazine well.
    r_out = 0.0172
    outline = []
    for a in range(0, -231, -5):
        t = math.radians(a)
        outline.append((r_out * math.cos(t), BORE + r_out * math.sin(t)))
    outline += [(-0.0094, BORE + r_out * math.sin(math.radians(50))), (-0.0094, BORE - 0.004), (-0.0068, BORE - 0.004),
                (-0.0068, BORE - 0.0135), (0.0068, BORE - 0.0135), (0.0068, BORE - 0.004), (0.0094, BORE - 0.004),
                (0.0094, BORE)]
    walls = prism("k98k_receiver_walls", outline, "xy", 0.1065, 0.1925, blued)
    thumb_cut = lathe("cutter_thumb", [(-0.01, 0.0), (-0.01, 0.0125), (0.01, 0.0125), (0.01, 0.0)], [blued],
                      origin=(-0.012, BORE + 0.0190, 0.172), axis=(1.0, 0.0, 0.0), segments=32)
    cut(walls, thumb_cut)
    parts.append(bevel(walls, 0.0004, 2))
    parts.append(box("k98k_follower", -0.0066, 0.0066, BORE - 0.0134, BORE - 0.0112, 0.108, 0.191, blued, 0.0005))

    bridge = lathe("k98k_receiver_bridge", [(0.1920, 0.0), (0.1920, 0.0163), (0.1928, 0.0170), (0.2272, 0.0170),
                                            (0.2280, 0.0163), (0.2280, 0.0)], [blued], segments=56)
    clip_guide = box("cutter_clip_guide", -0.0052, 0.0052, BORE + 0.0118, BORE + 0.03, 0.1910, 0.2015, blued)
    handle_notch = box("cutter_handle_notch", 0.004, 0.03, BORE - 0.0060, BORE + 0.0066, 0.2155, 0.2295, blued)
    cut(bridge, clip_guide, handle_notch)
    parts.append(bridge)

    tang = rounded([(-0.0088, 0.2265), (0.0088, 0.2265), (0.0066, 0.309), (0.0, 0.3155), (-0.0066, 0.309)],
                   [0.0, 0.0, 0.004, 0.0055, 0.004], 5)
    parts.append(prism("k98k_tang", tang, "xz", -0.0488, -0.0455, blued, 0.0006))

    stop = rounded([(0.1985, BORE - 0.0030), (0.2370, BORE - 0.0040), (0.2440, BORE + 0.0010), (0.2390, BORE + 0.0078),
                    (0.1985, BORE + 0.0058)], [0.001, 0.003, 0.003, 0.003, 0.001], 4)
    parts.append(prism("k98k_bolt_stop", stop, "zy", -0.0198, -0.0164, blued, 0.0005))

    # Floor plate and trigger guard under the stock, and the trigger.
    plate = rounded([(-0.0118, 0.0680), (0.0118, 0.0680), (0.0118, 0.2140), (-0.0118, 0.2140)], [0.0115, 0.0115, 0.0, 0.0], 8)
    parts.append(prism("k98k_floor_plate", plate, "xz", BORE - 0.0820, BORE - 0.0788, blued, 0.0006))
    guard = rounded([(-0.0076, 0.2130), (0.0076, 0.2130), (0.0076, 0.2900), (-0.0076, 0.2900)], [0.0, 0.0, 0.0072, 0.0072], 6)
    parts.append(prism("k98k_guard_plate", guard, "xz", BORE - 0.0822, BORE - 0.0790, blued, 0.0006))
    bow = smooth_path([(0.0, BORE - 0.0805, 0.2155), (0.0, BORE - 0.0905, 0.2175), (0.0, BORE - 0.1005, 0.2250),
                       (0.0, BORE - 0.1055, 0.2400), (0.0, BORE - 0.1055, 0.2620), (0.0, BORE - 0.1010, 0.2790),
                       (0.0, BORE - 0.0920, 0.2875), (0.0, BORE - 0.0810, 0.2905)], 6)
    profile = rounded([(-0.0016, -0.0036), (0.0016, -0.0036), (0.0016, 0.0036), (-0.0016, 0.0036)], 0.0012, 3)
    parts.append(sweep("k98k_guard_bow", bow, profile, blued, up=(1.0, 0.0, 0.0)))
    # The guard's rear tang, following the bottom of the wrist.
    tang_path = []
    for k in range(9):
        z = 0.288 + k * 0.0055
        tang_path.append((0.0, STOCK(z)[2] + 0.0004, z))
    parts.append(sweep("k98k_guard_tang", smooth_path(tang_path, 2), rounded([(-0.0012, -0.0048), (0.0012, -0.0048),
                                                                               (0.0012, 0.0048), (-0.0012, 0.0048)], 0.0009, 3),
                       blued, scales=[(1.0 - 0.25 * k / 16, 1.0) for k in range(17)], up=(1.0, 0.0, 0.0)))
    trigger = smooth_path([(0.0, BORE - 0.0790, 0.2470), (0.0, BORE - 0.0870, 0.2455), (0.0, BORE - 0.0950, 0.2462),
                           (0.0, BORE - 0.1005, 0.2500)], 6)
    profile = rounded([(-0.0017, -0.0023), (0.0017, -0.0023), (0.0017, 0.0023), (-0.0017, 0.0023)], 0.0010, 3)
    parts.append(sweep("k98k_trigger", trigger, profile, blued, scales=[1.0 - 0.25 * k / 18 for k in range(19)], up=(1.0, 0.0, 0.0)))
    # Guard screws, at the front of the floor plate and behind the bow.
    for z in (0.0605, 0.2985):
        y = STOCK(z)[2] - 0.0009
        head = lathe(f"k98k_guard_screw_{z:.3f}", [(0.0, 0.0), (0.0, 0.0046), (0.0009, 0.0046), (0.0014, 0.0036), (0.0016, 0.0)],
                     [blued], origin=(0.0, y + 0.0005, z), axis=(0.0, -1.0, 0.0), segments=28)
        slot_cutter = box("cutter_screw_slot", -0.006, 0.006, y - 0.004, y - 0.0007, z - 0.0004, z + 0.0004, blued)
        cut(head, slot_cutter)
        parts.append(head)
    return parts


def build_butt_plate(blued):
    sections = []
    for z, grow_by in ((0.5795, 0.0006), (0.5800, 0.0008), (0.5870, 0.0009), (0.5893, 0.0006), (0.5902, -0.0004)):
        section = STOCK(min(z, 0.584))
        sections.append((z,) + grow(section, grow_by)[1:])
    return [loft("k98k_butt_plate", sections, blued, 56)]


def build_bolt(bright, blued):
    """The bolt (turns and slides) and its sleeve (only slides)."""
    bolt = [lathe("bolt_body", [(0.0575, 0.0), (0.0575, 0.0080), (0.0583, 0.0089), (0.2250, 0.0089), (0.2250, 0.0)],
                  [bright], segments=40)]
    for side in (-1.0, 1.0):
        bolt.append(box(f"bolt_lug_{side:+.0f}", min(side * 0.0084, side * 0.0124), max(side * 0.0084, side * 0.0124),
                        BORE - 0.0042, BORE + 0.0042, 0.0578, 0.0772, bright, 0.0007))
    bolt.append(box("bolt_handle_root", 0.0062, 0.0168, BORE - 0.0058, BORE + 0.0058, 0.2160, 0.2290, bright, 0.0010, 3))
    stem = smooth_path([(0.0120, BORE - 0.0005, 0.2222), (0.0215, BORE - 0.0030, 0.2235), (0.0275, BORE - 0.0095, 0.2255),
                        (0.0302, BORE - 0.0185, 0.2275), (0.0310, BORE - 0.0275, 0.2290)], 6)
    bolt.append(sweep("bolt_handle", stem, 1.0, bright, scales=[0.0054 - 0.0011 * k / 24 for k in range(25)],
                      up=(0.0, 0.0, 1.0)))
    direction = (Vector(stem[-1]) - Vector(stem[-4])).normalized()
    bolt.append(lathe("bolt_knob", [(-0.0045, 0.0042), (-0.0010, 0.0060), (0.0010, 0.0083), (0.0040, 0.0096), (0.0075, 0.0100),
                                    (0.0110, 0.0096), (0.0140, 0.0083), (0.0165, 0.0062), (0.0182, 0.0035), (0.0188, 0.0)],
                      [bright], origin=tuple(Vector(stem[-1])), axis=tuple(direction), segments=36))

    sleeve = [lathe("sleeve_shroud", [(0.2262, 0.0), (0.2262, 0.0118), (0.2270, 0.0125), (0.2302, 0.0125), (0.2310, 0.0114),
                                      (0.2560, 0.0114), (0.2585, 0.0105), (0.2600, 0.0)], [blued], segments=40)]
    sleeve.append(lathe("sleeve_safety_hub", [(0.2365, 0.0), (0.2365, 0.0040), (0.2372, 0.0046), (0.2558, 0.0046),
                                              (0.2565, 0.0040), (0.2565, 0.0)], [blued],
                        origin=(0.0, BORE + 0.0102, 0.0), segments=24))
    wing = rounded([(-0.0185, 0.2375), (-0.0015, 0.2375), (-0.0015, 0.2555), (-0.0185, 0.2555)], [0.008, 0.0, 0.0, 0.008], 6)
    sleeve.append(prism("sleeve_safety_wing", wing, "xz", BORE + 0.0086, BORE + 0.0112, blued, 0.0005))
    sleeve.append(lathe("sleeve_cocking_piece", [(0.2595, 0.0), (0.2595, 0.0074), (0.2760, 0.0074), (0.2780, 0.0086),
                                                 (0.2900, 0.0086), (0.2928, 0.0076), (0.2950, 0.0050), (0.2958, 0.0)],
                        [blued], segments=36))
    sleeve.append(box("sleeve_cocking_lug", -0.0038, 0.0038, BORE - 0.0128, BORE - 0.0040, 0.2595, 0.2885, blued, 0.0007))
    # The long extractor along the right of the bolt, held by its collar.
    sleeve.append(lathe("sleeve_collar", [(0.0985, 0.0), (0.0985, 0.0093), (0.0990, 0.0097), (0.1055, 0.0097),
                                          (0.1060, 0.0093), (0.1060, 0.0)], [bright], segments=40))
    arc = [(math.cos(math.radians(a)) * 0.0107, BORE + math.sin(math.radians(a)) * 0.0107) for a in range(-10, 31, 5)]
    arc += [(math.cos(math.radians(a)) * 0.0088, BORE + math.sin(math.radians(a)) * 0.0088) for a in range(30, -11, -5)]
    extractor = prism("sleeve_extractor", arc, "xy", 0.0585, 0.1540, bright)
    sleeve.append(bevel(extractor, 0.0006, 2))
    return bolt, sleeve


def clear_scene():
    if bpy.app.background:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        return
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.images):
        for block in list(collection):
            if block.users == 0:
                collection.remove(block)


# ================================================================== baking

def use_gpu():
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    preferences = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA", "HIP", "ONEAPI", "METAL"):
        try:
            preferences.compute_device_type = kind
        except TypeError:
            continue
        preferences.get_devices()
        devices = [d for d in preferences.devices if d.type == kind]
        if devices:
            for device in devices:
                device.use = True
            scene.cycles.device = "GPU"
            print(f"[rifle] baking on {kind}: {', '.join(d.name for d in devices)}", flush=True)
            return
    scene.cycles.device = "CPU"


def join(name, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    joined.data.name = name
    # Faces with more than four corners become triangles: tangents (for the
    # normal maps) can only be worked out on triangles and quads, and the bake
    # and the export must use the same ones.
    bm = bmesh.new()
    bm.from_mesh(joined.data)
    bmesh.ops.triangulate(bm, faces=[face for face in bm.faces if len(face.verts) > 4], ngon_method="BEAUTY")
    bm.to_mesh(joined.data)
    bm.free()
    return joined


def unwrap(obj):
    """A UV atlas ("bake") for the whole part, islands scaled to one texel density."""
    obj.data.uv_layers.new(name="bake")
    obj.data.uv_layers.active = obj.data.uv_layers["bake"]
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(50.0), island_margin=0.0, area_weight=0.0, correct_aspect=True,
                             scale_to_bounds=False)
    bpy.ops.uv.pack_islands(rotate=True, rotate_method="ANY", margin_method="FRACTION", margin=0.003, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")


def bake_pass(obj, kind, output, image):
    """Bakes one map into `image`: kind "EMIT" with the materials' OUT_<output>, or "NORMAL" / "AO"."""
    for slot in obj.material_slots:
        nodes = slot.material.node_tree.nodes
        links = slot.material.node_tree.links
        target = nodes.get("BAKE_target") or nodes.new("ShaderNodeTexImage")
        target.name = "BAKE_target"
        target.image = image
        nodes.active = target
        out = next(n for n in nodes if n.type == "OUTPUT_MATERIAL")
        bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
        if kind == "EMIT":
            emit = nodes.get("BAKE_emit") or nodes.new("ShaderNodeEmission")
            emit.name = "BAKE_emit"
            links.new(nodes[f"OUT_{output}"].outputs[0], emit.inputs["Color"])
            links.new(emit.outputs[0], out.inputs["Surface"])
        else:
            links.new(bsdf.outputs[0], out.inputs["Surface"])
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    scene = bpy.context.scene
    scene.cycles.samples = {"EMIT": 48, "NORMAL": 48, "AO": 128}[kind]
    if kind == "NORMAL":
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT", margin=8, margin_type="EXTEND", use_clear=True)
    else:
        bpy.ops.object.bake(type=kind, margin=8, margin_type="EXTEND", use_clear=True)


def pixels(image):
    data = np.empty(image.size[0] * image.size[1] * 4, dtype=np.float32)
    image.pixels.foreach_get(data)
    return data.reshape(-1, 4)


def save_image(name, size, rgb, colour, folder):
    image = bpy.data.images.new(name, size, size, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    data = np.ones((size * size, 4), dtype=np.float32)
    data[:, :3] = rgb
    image.pixels.foreach_set(data.ravel())
    image.filepath_raw = str(folder / f"{name}.png")
    image.file_format = "PNG"
    image.save()
    return image


def gltf_output_group():
    """The node group the glTF exporter reads ambient occlusion from."""
    group = bpy.data.node_groups.get("glTF Material Output")
    if group is None:
        group = bpy.data.node_groups.new("glTF Material Output", "ShaderNodeTree")
        group.interface.new_socket(name="Occlusion", in_out="INPUT", socket_type="NodeSocketFloat")
    return group


def baked_material(name, colour, orm, normal):
    """The game's material: colour, occlusion/roughness/metal (R/G/B, as glTF packs them) and normal maps."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    colour_node = nodes.new("ShaderNodeTexImage")
    colour_node.image = colour
    links.new(colour_node.outputs["Color"], bsdf.inputs["Base Color"])
    orm_node = nodes.new("ShaderNodeTexImage")
    orm_node.image = orm
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(orm_node.outputs["Color"], split.inputs["Color"])
    links.new(split.outputs["Green"], bsdf.inputs["Roughness"])
    links.new(split.outputs["Blue"], bsdf.inputs["Metallic"])
    occlusion = nodes.new("ShaderNodeGroup")
    occlusion.node_tree = gltf_output_group()
    links.new(split.outputs["Red"], occlusion.inputs["Occlusion"])
    normal_node = nodes.new("ShaderNodeTexImage")
    normal_node.image = normal
    normal_map = nodes.new("ShaderNodeNormalMap")
    normal_map.uv_map = "bake"
    links.new(normal_node.outputs["Color"], normal_map.inputs["Color"])
    links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
    mat["game_ready"] = 1  # export_model.py keeps it as it is
    return mat


def bake(groups):
    """Bakes each group of objects (name -> objects) into its own atlas and material."""
    use_gpu()
    scene = bpy.context.scene
    scene.world = scene.world or bpy.data.worlds.new("bake")
    scene.world.light_settings.distance = 0.03
    folder = Path(tempfile.mkdtemp(prefix="k98k_bake_"))
    joined = {}
    for name, objects in groups.items():
        # Each group bakes into its own images, so it needs its own copies of shared materials.
        copies = {}
        for obj in objects:
            for slot in obj.material_slots:
                if slot.material.name not in copies:
                    copies[slot.material.name] = slot.material.copy()
                slot.material = copies[slot.material.name]
        joined[name] = join(name, objects)
        unwrap(joined[name])

    for name, obj in joined.items():
        size = ATLASES[name]
        # The bolt and sleeve move: bake them on their own, away from the rifle's shadows.
        alone = not name.startswith("k98k")
        for other in joined.values():
            other.hide_render = alone and other is not obj
        scene.world.light_settings.distance = 0.012 if alone else 0.03
        maps = {}
        for key, kind, output, colour in (("colour", "EMIT", "color", True), ("roughness", "EMIT", "roughness", False),
                                          ("metallic", "EMIT", "metallic", False), ("normal", "NORMAL", None, False),
                                          ("ao", "AO", None, False)):
            image = bpy.data.images.new(f"{name}_{key}_raw", size, size, alpha=False, float_buffer=not colour)
            image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
            bake_pass(obj, kind, output, image)
            maps[key] = pixels(image)
            print(f"[rifle] baked {name} {key}", flush=True)
        colour = save_image(f"{name}_color", size, maps["colour"][:, :3], True, folder)
        orm = np.stack([maps["ao"][:, 0], maps["roughness"][:, 0], maps["metallic"][:, 0]], axis=1)
        orm = save_image(f"{name}_orm", size, np.clip(orm, 0.0, 1.0), False, folder)
        normal = save_image(f"{name}_normal", size, np.clip(maps["normal"][:, :3], 0.0, 1.0), False, folder)

        final = baked_material(name, colour, orm, normal)
        obj.data.materials.clear()
        obj.data.materials.append(final)
        for polygon in obj.data.polygons:
            polygon.material_index = 0
        if "grain" in obj.data.uv_layers:
            obj.data.uv_layers.remove(obj.data.uv_layers["grain"])
    for obj in joined.values():
        obj.hide_render = False


# ================================================================== build

def build():
    clear_scene()
    walnut = walnut_material()
    blued = steel_material("blued_steel", (0.045, 0.048, 0.058), (0.055, 0.048, 0.050), BLUED_ROUGHNESS, 1.0,
                           STEEL_EDGE_ROUNDING)
    bright = steel_material("bolt_steel", (0.56, 0.55, 0.53), (0.46, 0.45, 0.44), BOLT_ROUGHNESS, 0.0, STEEL_EDGE_ROUNDING)
    bore = bore_material()

    stock, stock_parts = build_stock(walnut, blued, bore)
    rifle = [stock] + stock_parts
    rifle += build_barrel(blued, bore)
    rifle += build_bands(walnut, blued)
    rifle += build_receiver(blued, bore)
    rifle += build_butt_plate(blued)
    bolt, sleeve = build_bolt(bright, blued)

    if BAKE:
        wood = [obj for obj in rifle if obj.material_slots[0].material == walnut]
        metal = [obj for obj in rifle if obj not in wood]
        bake({"k98k_wood": wood, "k98k_metal": metal, "bolt_k98k": bolt, "sleeve_k98k": sleeve})


# export_model.py runs this script as __build__; build_case.py loads it for its helpers.
if __name__ == "__build__":
    build()
