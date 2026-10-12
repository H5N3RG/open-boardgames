# Erzeugt die 3D-Assets des Damespiels reproduzierbar mit Blender.
#
#   blender --background --factory-startup --python blender/make_checkers_assets.py -- <projektverzeichnis>
#
# Ausgabe: assets/games/checkers/models/{man,king,tiles_light,tiles_dark,frame}.glb
#
# Masseinheit: 1.0 = Kantenlaenge eines Feldes. Feld (spalte, reihe) hat seinen
# Mittelpunkt bei (spalte - 3.5, reihe - 3.5); a1 ist dunkel. Die Spielflaeche
# ist die Ebene z = 0 (Blender), Steine stehen mit der Unterseite auf z = 0.
#
#   man          Spielstein mit geriffeltem Rand, stapelbar
#   king         Dame: zwei gestapelte Steine mit Krone
#   tiles_light  die 32 hellen Felder als einzelne, leicht gefaste Plaettchen
#   tiles_dark   die 32 dunklen Felder
#   frame        Rahmen mit Fugenboden und zwei seitlichen Ablagen fuer geschlagene Steine
#
# Die Geometrie-Konstanten unten muessen zu src/games/checkers/view.cpp passen.

import bpy
import bmesh
import math
import os
import sys
from mathutils import Matrix

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.abspath(argv[0] if argv else os.path.join(os.path.dirname(__file__), ".."))
MODEL_DIR = os.path.join(ROOT, "assets", "games", "checkers", "models")
os.makedirs(MODEL_DIR, exist_ok=True)

# ---- Geometrie (siehe view.cpp)
PIECE_R = 0.37
PIECE_H = 0.15
RIBS = 36              # Riffel am Rand
TILE = 0.985           # Plaettchen etwas kleiner als das Feld -> feine Fuge
TILE_H = 0.08
FRAME_W = 0.45         # Rahmenbreite vorn/hinten
TRAY_W = 1.4           # Rahmenbreite links/rechts (mit Ablage)
FRAME_TOP = 0.08
TRAY_DEPTH = 0.05
TRAY_LEN = 7.4
TRAY_WIDTH = 0.95


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def add_box(bm, center, size):
    m = Matrix.Translation(center) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.create_cube(bm, size=1.0, matrix=m)


def obj_from_bm(name, bm):
    mesh = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def activate(obj):
    for o in bpy.context.scene.objects:
        o.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def boolean(obj, other, operation):
    activate(obj)
    mod = obj.modifiers.new("bool", "BOOLEAN")
    mod.operation = operation
    mod.object = other
    try:
        mod.solver = "EXACT"
    except TypeError:
        pass
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(other, do_unlink=True)


def bevel(obj, width, segments=2, angle=30):
    activate(obj)
    mod = obj.modifiers.new("bevel", "BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle)
    bpy.ops.object.modifier_apply(modifier=mod.name)


def finish_shading(obj, sharp_angle=38):
    mesh = obj.data
    for p in mesh.polygons:
        p.use_smooth = True
    try:
        mesh.set_sharp_from_angle(angle=math.radians(sharp_angle))
    except AttributeError:  # aeltere Blender-Versionen
        mesh.use_auto_smooth = True
        mesh.auto_smooth_angle = math.radians(sharp_angle)


# ---------------------------------------------------------------- Steine

def piece_profile():
    """(r, z, riffel): Querschnitt eines Steins von der Mitte unten nach oben zur Mitte."""
    R, H = PIECE_R, PIECE_H
    dip = 0.02
    return [
        (R - 0.035, 0.0, 0), (R, 0.022, 1), (R, H - 0.022, 1), (R - 0.035, H, 0),   # geriffelte Flanke
        (R - 0.085, H, 0), (R - 0.10, H - dip, 0),                                   # erhabener Randring
        (0.17, H - dip, 0), (0.155, H - 0.004, 0), (0.105, H - 0.004, 0), (0.09, H - dip, 0),  # Mittelring
    ]


def add_piece(bm, z0=0.0):
    """Stein als Ringe aus Punkten; am Rand springt jeder zweite Punkt nach innen (Riffelung)."""
    seg = RIBS * 2
    rings = []
    for r, z, rib in piece_profile():
        ring = []
        for i in range(seg):
            a = 2 * math.pi * i / seg
            rr = r * (1.0 - 0.045 * rib * (i % 2))
            ring.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a), z0 + z)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(list(reversed(rings[0])))   # Boden
    bm.faces.new(rings[-1])                  # Mitte oben


def make_man():
    bm = bmesh.new()
    add_piece(bm)
    o = obj_from_bm("man", bm)
    finish_shading(o, 24)
    return o


def make_king():
    """Zwei gestapelte Steine, obenauf eine kleine Krone."""
    bm = bmesh.new()
    add_piece(bm)
    add_piece(bm, PIECE_H)
    o = obj_from_bm("king", bm)
    # Krone: gezackter Umriss, flach extrudiert, liegt in der Mulde des oberen Steins
    s = 0.72
    outline = [(-0.20, -0.13), (0.20, -0.13), (0.25, 0.13), (0.125, 0.0), (0.0, 0.16), (-0.125, 0.0), (-0.25, 0.13)]
    z0, z1 = 2 * PIECE_H - 0.03, 2 * PIECE_H + 0.035
    bmc = bmesh.new()
    face = bmc.faces.new([bmc.verts.new((x * s, y * s, z0)) for x, y in outline])
    ret = bmesh.ops.extrude_face_region(bmc, geom=[face])
    bmesh.ops.translate(bmc, verts=[e for e in ret["geom"] if isinstance(e, bmesh.types.BMVert)],
                        vec=(0, 0, z1 - z0))
    bmesh.ops.triangulate(bmc, faces=bmc.faces)
    crown = obj_from_bm("crown", bmc)
    bevel(crown, 0.008, 2, angle=50)
    activate(o)
    crown.select_set(True)
    bpy.ops.object.join()
    finish_shading(o, 24)
    return o


# ---------------------------------------------------------------- Brett

def make_tiles(dark):
    bm = bmesh.new()
    for f in range(8):
        for r in range(8):
            if ((f + r) % 2 == 0) == dark:
                add_box(bm, (f - 3.5, r - 3.5, -TILE_H / 2), (TILE, TILE, TILE_H))
    o = obj_from_bm("tiles_dark" if dark else "tiles_light", bm)
    bevel(o, 0.012, 2)
    finish_shading(o, 30)
    return o


def make_frame():
    """Rahmen um das Brett mit Fugenboden; links und rechts verbreitert zur Ablage."""
    sx, sy = 8 + 2 * TRAY_W, 8 + 2 * FRAME_W
    bottom = -0.30
    bm = bmesh.new()
    add_box(bm, (0, 0, (FRAME_TOP + bottom) / 2), (sx, sy, FRAME_TOP - bottom))
    o = obj_from_bm("frame", bm)
    # Vertiefung fuer die Plaettchen: der Boden darunter bleibt stehen und zeigt sich in den Fugen
    bmh = bmesh.new()
    add_box(bmh, (0, 0, -TILE_H - 0.005 + 0.5), (8.0, 8.0, 1.0))
    boolean(o, obj_from_bm("hole", bmh), "DIFFERENCE")
    bevel(o, 0.04, 3)
    for side in (-1, 1):
        bmt = bmesh.new()
        add_box(bmt, (side * (4 + TRAY_W / 2), 0, FRAME_TOP), (TRAY_WIDTH, TRAY_LEN, 2 * TRAY_DEPTH))
        tray = obj_from_bm("tray", bmt)
        bevel(tray, 0.03, 3)
        boolean(o, tray, "DIFFERENCE")
    bmb = bmesh.new()
    add_box(bmb, (0, 0, bottom - 0.03), (sx + 0.3, sy + 0.3, 0.1))
    base = obj_from_bm("base", bmb)
    bevel(base, 0.03, 2)
    activate(o)
    base.select_set(True)
    bpy.ops.object.join()
    finish_shading(o, 30)
    return o


def export(obj, name):
    activate(obj)
    path = os.path.join(MODEL_DIR, name + ".glb")
    kwargs = dict(filepath=path, export_format="GLB", use_selection=True,
                  export_apply=True, export_yup=True)
    try:
        bpy.ops.export_scene.gltf(**kwargs, export_materials="NONE")
    except TypeError:
        bpy.ops.export_scene.gltf(**kwargs)
    print("exportiert:", path, len(obj.data.polygons), "Polygone")


def main():
    for name, fn in (("man", make_man), ("king", make_king),
                     ("tiles_light", lambda: make_tiles(False)), ("tiles_dark", lambda: make_tiles(True)),
                     ("frame", make_frame)):
        reset_scene()
        export(fn(), name)


main()
