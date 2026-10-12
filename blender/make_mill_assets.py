# Erzeugt die 3D-Assets des Muehlespiels reproduzierbar mit Blender.
#
#   blender --background --factory-startup --python blender/make_mill_assets.py -- <projektverzeichnis>
#
# Ausgabe: assets/games/mill/models/{stone,board,inlay,frame}.glb
#
# Masseinheit: 1.0 = Abstand zweier Nachbarpunkte auf dem innersten Ring. Das
# Raster hat 7x7 Positionen, Punkt (spalte, reihe) liegt bei
# (spalte - 3, reihe - 3). Die Spielflaeche ist die Ebene z = 0 (Blender),
# Steine liegen mit der Unterseite auf z = 0.
#
#   stone   Spielstein, Radius 0.36, Hoehe 0.17, mit zwei Zierrillen
#   board   Spielflaeche 7.4 x 7.4 mit eingefraesten Linien und Punktmulden
#   inlay   Einlage, die in den Fraesungen liegt (Linien + Punkte), eigene Farbe
#   frame   Rahmen mit zwei Ablagemulden fuer je neun Steine und Sockel
#
# Die Geometrie-Konstanten unten muessen zu src/games/mill/view.cpp passen.

import bpy
import bmesh
import math
import os
import sys
from mathutils import Matrix

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.abspath(argv[0] if argv else os.path.join(os.path.dirname(__file__), ".."))
MODEL_DIR = os.path.join(ROOT, "assets", "games", "mill", "models")
os.makedirs(MODEL_DIR, exist_ok=True)

SEGMENTS = 64

# ---- Geometrie (siehe view.cpp)
STONE_R = 0.36
STONE_H = 0.17
BOARD = 7.4            # Kantenlaenge der Spielflaeche
GROOVE_W = 0.085       # Breite der eingefraesten Linien
GROOVE_D = 0.035       # Tiefe der Fraesung
POINT_R = 0.15         # Radius der Punktmulden
INLAY_GAP = 0.006      # Luft zwischen Einlage und Fraeskante
INLAY_TOP = -0.010     # Einlage liegt knapp unter der Spielflaeche
FRAME_W = 0.45         # Rahmenbreite links/rechts
TRAY_W = 1.35          # Rahmenbreite vorn/hinten (mit Ablage)
FRAME_TOP = 0.08
TRAY_DEPTH = 0.05      # Ablagemulde: Boden bei FRAME_TOP - TRAY_DEPTH
TRAY_LEN = 7.3
TRAY_WIDTH = 0.92

# Ringe (Halbkantenlaenge) und Verbindungen zwischen den Seitenmitten
RINGS = (3, 2, 1)
POINTS = [(x * r, y * r) for r in RINGS
          for x, y in ((-1, 1), (0, 1), (1, 1), (-1, 0), (1, 0), (-1, -1), (0, -1), (1, -1))]
SEGMENTS_2D = []
for r in RINGS:
    SEGMENTS_2D += [((-r, r), (r, r)), ((-r, -r), (r, -r)), ((-r, -r), (-r, r)), ((r, -r), (r, r))]
SEGMENTS_2D += [((0, 1), (0, 3)), ((0, -3), (0, -1)), ((1, 0), (3, 0)), ((-3, 0), (-1, 0))]


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def arc(cz, radius, a0, a1, n=10, cr=0.0):
    """Kreisbogen im Profil (r, z): Mittelpunkt (cr, cz), Winkel in Grad."""
    pts = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        pts.append((cr + radius * math.cos(a), cz + radius * math.sin(a)))
    return pts


def lathe(bm, profile, segments=SEGMENTS):
    """Rotiert ein (r, z)-Profil um die Z-Achse."""
    verts = [bm.verts.new((r, 0.0, z)) for r, z in profile]
    edges = [bm.edges.new((verts[i], verts[i + 1])) for i in range(len(verts) - 1)]
    bmesh.ops.spin(bm, geom=verts + edges, cent=(0, 0, 0), axis=(0, 0, 1),
                   angle=2 * math.pi, steps=segments, use_merge=True)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)


def add_box(bm, center, size):
    m = Matrix.Translation(center) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.create_cube(bm, size=1.0, matrix=m)


def add_disc(bm, center, radius, height, segments=40):
    """Stehender Zylinder, center = Mittelpunkt."""
    m = Matrix.Translation(center)
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments,
                          radius1=radius, radius2=radius, depth=height, matrix=m)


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


def line_volume(name, width, point_r, z0, z1):
    """Ein zusammenhaengender Koerper aus allen Linien und Punktscheiben zwischen z0 und z1."""
    h, zc = z1 - z0, (z0 + z1) / 2
    parts = []
    for i, ((ax, ay), (bx, by)) in enumerate(SEGMENTS_2D):
        bm = bmesh.new()
        # an den Enden um die halbe Breite verlaengern, damit Ecken geschlossen sind
        sx = abs(bx - ax) + width if ax != bx else width
        sy = abs(by - ay) + width if ay != by else width
        add_box(bm, ((ax + bx) / 2, (ay + by) / 2, zc), (sx, sy, h))
        parts.append(obj_from_bm(f"{name}_l{i}", bm))
    for i, (x, y) in enumerate(POINTS):
        bm = bmesh.new()
        add_disc(bm, (x, y, zc), point_r, h)
        parts.append(obj_from_bm(f"{name}_p{i}", bm))
    # sauber vereinigen (keine inneren Flaechen), damit der Schnitt ins Brett exakt wird
    base = parts[0]
    for p in parts[1:]:
        boolean(base, p, "UNION")
    base.name = name
    return base


# ---------------------------------------------------------------- Modelle

def make_stone():
    """Flacher Stein mit rundem Rand und zwei konzentrischen Zierrillen."""
    rr = STONE_H / 2                      # Randradius: halbe Hoehe -> voll gerundete Kante
    flat = STONE_R - rr                   # Radius der ebenen Deckflaeche
    top = STONE_H
    dip = 0.016
    prof = [(0.0, 0.0), (flat, 0.0)]
    prof += arc(rr, rr, -90, 90, 14, cr=flat)[1:]
    # Deckflaeche von aussen nach innen: Rille, Steg, Rille, flache Mitte
    r1, r2 = flat - 0.035, flat - 0.085   # aeussere Rille
    r3, r4 = flat - 0.135, flat - 0.180   # innere Rille
    prof += [(r1, top), (r1 - 0.012, top - dip), (r2 + 0.012, top - dip), (r2, top),
             (r3, top), (r3 - 0.012, top - dip), (r4 + 0.012, top - dip), (r4, top),
             (0.0, top)]
    bm = bmesh.new()
    lathe(bm, prof)
    o = obj_from_bm("stone", bm)
    finish_shading(o, 30)
    return o


def make_board():
    """Spielflaeche mit eingefraesten Linien und Punktmulden."""
    bm = bmesh.new()
    add_box(bm, (0, 0, -0.11), (BOARD, BOARD, 0.22))
    o = obj_from_bm("board", bm)
    cutter = line_volume("cut", GROOVE_W, POINT_R, -GROOVE_D, 0.05)
    boolean(o, cutter, "DIFFERENCE")
    finish_shading(o, 30)
    return o


def make_inlay():
    """Einlage in den Fraesungen: etwas schmaler als die Nut, knapp unter der Oberflaeche."""
    o = line_volume("inlay", GROOVE_W - 2 * INLAY_GAP, POINT_R - INLAY_GAP, -GROOVE_D - 0.01, INLAY_TOP)
    finish_shading(o, 30)
    return o


def make_frame():
    """Rahmen um die Spielflaeche, vorn und hinten verbreitert zur Steinablage."""
    sx, sy = BOARD + 2 * FRAME_W, BOARD + 2 * TRAY_W
    bottom = -0.30
    bm = bmesh.new()
    add_box(bm, (0, 0, (FRAME_TOP + bottom) / 2), (sx, sy, FRAME_TOP - bottom))
    o = obj_from_bm("frame", bm)
    bmh = bmesh.new()
    add_box(bmh, (0, 0, 0), (BOARD, BOARD, 1.0))
    boolean(o, obj_from_bm("hole", bmh), "DIFFERENCE")
    bevel(o, 0.04, 3)
    # Ablagemulden nach dem Abrunden schneiden, damit ihre Kanten scharf bleiben
    for side in (-1, 1):
        bmt = bmesh.new()
        add_box(bmt, (0, side * (BOARD / 2 + TRAY_W / 2), FRAME_TOP), (TRAY_LEN, TRAY_WIDTH, 2 * TRAY_DEPTH))
        tray = obj_from_bm("tray", bmt)
        bevel(tray, 0.03, 3)
        boolean(o, tray, "DIFFERENCE")
    # Sockel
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
    for name, fn in (("stone", make_stone), ("board", make_board),
                     ("inlay", make_inlay), ("frame", make_frame)):
        reset_scene()
        export(fn(), name)


main()
