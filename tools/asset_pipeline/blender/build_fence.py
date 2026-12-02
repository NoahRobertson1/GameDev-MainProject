"""Builds the army's perimeter fence (data/locations/perimeter_fence.json),
its gate leaf and the keys to its gates, for export_model.py to export (the
"fence" entry in assets.json).

In game coordinates (metres, y up):

  fence_panel_*  one 4 m length of fence along X (x -2..2), its origin on
                 the ground under its middle: a concrete post at each end
                 and corrugated steel sheet between them, 2.6 m high, with
                 an outward-leaning top rail. The sheet and posts go 1.2 m
                 below the origin, so a panel standing on sloping ground
                 leaves no gap under it.
  fence_gate_*   a gate leaf, 3 m long and 2.4 m high: a door's model, its
                 origin the middle of its hinge edge, the leaf along +X.
  gate_key_*     a key on a ring with a plastic tag, lying flat, its origin
                 under its middle.

Uses build_farmhouse.py's helpers. Runs inside Blender with TEXTURES set to
the folder holding the AmbientCG downloads (assets_src/ambientcg).
"""

import importlib.util
from pathlib import Path


def load_farmhouse_helpers():
    spec = importlib.util.spec_from_file_location("build_farmhouse", Path(__file__).with_name("build_farmhouse.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)  # Its build() only runs when export_model.py runs it
    return module


house = load_farmhouse_helpers()
house.TEXTURES = Path(globals().get("TEXTURES", "assets_src/ambientcg"))
box, solid, material = house.box, house.solid, house.material


def build_panel():
    sheet = material("fence_sheet", "CorrugatedSteel006A", 1.6, tint=(0.62, 0.66, 0.62))
    concrete = material("fence_concrete", "Concrete034", 2.0, tint=(0.8, 0.8, 0.78))
    rust = material("fence_rust", "Rust004", 1.0, tint=(0.75, 0.7, 0.66))
    box("fence_panel_sheet", -2.0, 2.0, -1.2, 2.6, -0.02, 0.02, sheet)
    for x in (-2.0, 1.86):
        box(f"fence_panel_post_{x:+.1f}", x, x + 0.14, -1.2, 2.75, -0.08, 0.08, concrete)
    # Rails behind the sheet, and the top rail leaning out (north, -Z) for the wire.
    for y in (0.5, 2.3):
        box(f"fence_panel_rail_{y:.1f}", -2.0, 2.0, y, y + 0.06, 0.02, 0.07, rust)
    solid("fence_panel_top", [(-2.0, 2.6, -0.02), (2.0, 2.6, -0.02), (2.0, 2.6, 0.02), (-2.0, 2.6, 0.02),
                              (-2.0, 2.95, -0.32), (2.0, 2.95, -0.32), (2.0, 2.95, -0.28), (-2.0, 2.95, -0.28)], rust)


def build_gate():
    steel = material("gate_steel", "CorrugatedSteel006A", 1.6, tint=(0.5, 0.55, 0.5))
    rust = material("gate_rust", "Rust004", 1.0, tint=(0.7, 0.62, 0.56))
    # The leaf: origin at the middle of its hinge edge.
    box("fence_gate_sheet", 0.05, 2.95, -1.12, 1.2, -0.015, 0.015, steel)
    for y in (-1.15, 0.0, 1.14):
        box(f"fence_gate_bar_{y:+.2f}", 0.0, 3.0, y, y + 0.06, -0.035, 0.035, rust)
    for x in (0.0, 2.94):
        box(f"fence_gate_stile_{x:.2f}", x, x + 0.06, -1.15, 1.2, -0.035, 0.035, rust)
    # The lock: a box on the free edge, and its hasp.
    box("fence_gate_lock", 2.72, 2.92, -0.12, 0.1, -0.06, 0.06, rust)


def build_key():
    metal = material("key_metal", "Rust004", 0.3, tint=(1.0, 0.95, 0.85))
    tag = material("key_tag", "PaintedMetal006", 0.3, tint=(0.75, 0.2, 0.15))
    box("gate_key_shaft", -0.005, 0.005, 0.0, 0.004, -0.045, 0.01, metal)
    box("gate_key_bit_a", 0.005, 0.016, 0.0, 0.004, -0.045, -0.038, metal)
    box("gate_key_bit_b", 0.005, 0.012, 0.0, 0.004, -0.033, -0.027, metal)
    box("gate_key_bow", -0.014, 0.014, 0.0, 0.004, 0.01, 0.034, metal)
    box("gate_key_ring", -0.003, 0.003, 0.0, 0.003, 0.034, 0.05, metal)
    box("gate_key_tag", -0.016, 0.016, 0.0, 0.005, 0.05, 0.1, tag)


def build():
    house.clear_scene()
    build_panel()
    build_gate()
    build_key()


# export_model.py runs this script as __build__.
if __name__ == "__build__":
    build()
