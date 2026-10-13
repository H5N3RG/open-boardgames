# Erzeugt die Assets des Kartenspiels Mau-Mau reproduzierbar mit Blender.
#
#   blender --background --factory-startup --python blender/make_maumau_assets.py -- <projektverzeichnis>
#
# Ausgabe unter assets/games/maumau/:
#   cards.png          Kartenatlas 4096x2048, in einem Durchgang gerendert
#   models/board.glb   Spielflaeche, Oberseite bei z = 0
#   models/inlay.glb   Einlagen: Zierlinie, Plaetze fuer Talon und Ablage, Wunschfeld, Baender an den Sockeln
#   models/frame.glb   Rahmen mit Fuss; vorn und hinten verbreitert zum Kartensockel
#
# Kartensockel: in den Rahmen eingearbeiteter Keil mit rechtwinkligem Dreieck als
# Querschnitt. Die senkrechte Seite zeigt zur Spielflaeche, die Schraege
# (Hypotenuse) zum Spieler; daran lehnen die Handkarten.
#
# Atlas: 13 Spalten x 5 Zeilen, Zellen 312x408 px, die Karte liegt mit 292x400 px
# mittig darin (durchsichtiger Rand gegen Ausbluten beim Verkleinern).
#   Zeilen 0-3  Kreuz, Karo, Herz, Pik; Spalten Ass, 2-10, Bube, Dame, Koenig
#   Zeile 4     0 Rueckseite (hell, wird im Spiel eingefaerbt)
#               1-4 Farbsymbole (weiss, fuer das Wunschfeld)
#               5 Vorderseite mit Fragezeichen: Karte, deren Wert der Betrachter nicht kennt
# Bube, Dame und Koenig zeigen die Schachfiguren Springer, Dame und Koenig der
# Sammlung, doppelkoepfig wie bei klassischen Karten.
#
# Die Konstanten muessen zu src/games/maumau/view.cpp passen.

import bpy
import bmesh
import math
import os
import sys
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.abspath(argv[0] if argv else os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(ROOT, "assets", "games", "maumau")
MODEL_DIR = os.path.join(OUT_DIR, "models")
CHESS_MODELS = os.path.join(ROOT, "assets", "games", "chess", "models")
FONT = os.path.join(ROOT, "assets", "fonts", "DejaVuSans-Bold.ttf")
os.makedirs(MODEL_DIR, exist_ok=True)

# ---- Atlas (siehe view.cpp)
ATLAS_W, ATLAS_H = 4096, 2048
CELL_W, CELL_H = 312, 408
CARD_W, CARD_H = 292, 400
PX = 1.0 / CARD_W                 # eine Karte ist 1.0 breit
CW, CH = 1.0, CARD_H * PX         # Kartengroesse in Szeneneinheiten
CORNER = 0.07

SUITS = ["♣", "♦", "♥", "♠"]      # Zeilen 0-3
RANKS = ["A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "B", "D", "K"]
RED = (0.72, 0.04, 0.06, 1)
BLACK = (0.03, 0.03, 0.04, 1)
PAPER = (0.97, 0.96, 0.93, 1)

# ---- Brett (siehe view.cpp); Blender-y zeigt vom Betrachter weg
BOARD_W, BOARD_D = 8.4, 5.6       # Spielflaeche
FRAME_W = 0.45                    # Rahmenbreite links/rechts
RACK_D = 1.15                     # Rahmenbreite vorn/hinten (mit Kartensockel)
FRAME_TOP = 0.08
RACK_GAP = 0.20                   # Rahmen zwischen Spielflaeche und Sockelwand
RACK_SLOPE = 0.62                 # Laenge der Schraege
RACK_ANGLE = math.radians(65)
RACK_LEN = BOARD_W
STOCK_X, PILE_X, WISH_X = -0.80, 0.80, 2.75
WISH_R = 0.46

materials = {}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials.clear()


def flat(color):
    """Unbeleuchtetes Material: exakt diese Farbe im Bild."""
    key = ("flat",) + tuple(color)
    if key not in materials:
        m = bpy.data.materials.new("flat")
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        em = nt.nodes.new("ShaderNodeEmission")
        em.inputs["Color"].default_value = color
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(em.outputs[0], out.inputs["Surface"])
        materials[key] = m
    return materials[key]


def glossy(color, roughness=0.3, metallic=0.0):
    key = ("glossy",) + tuple(color) + (roughness, metallic)
    if key not in materials:
        m = bpy.data.materials.new("glossy")
        m.use_nodes = True
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Base Color"].default_value = color
        b.inputs["Roughness"].default_value = roughness
        b.inputs["Metallic"].default_value = metallic
        materials[key] = m
    return materials[key]


def link(obj):
    bpy.context.scene.collection.objects.link(obj)
    return obj


def cell_center(col, row):
    x = (col * CELL_W + CELL_W / 2) * PX - ATLAS_W * PX / 2
    y = ATLAS_H * PX / 2 - (row * CELL_H + CELL_H / 2) * PX
    return Vector((x, y, 0.0))


def rounded_rect(w, h, r, n=10):
    pts = []
    for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90),
                       (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def polygon(name, pts, color, z=0.0):
    bm = bmesh.new()
    bm.faces.new([bm.verts.new((x, y, z)) for x, y in pts])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(flat(color))
    return bpy.data.objects.new(name, mesh)


def outline(name, w, h, r, width, color, z=0.0):
    """Rahmenlinie: Band zwischen zwei abgerundeten Rechtecken."""
    outer, inner = rounded_rect(w, h, r), rounded_rect(w - 2 * width, h - 2 * width, max(r - width, 0.01))
    bm = bmesh.new()
    vo = [bm.verts.new((x, y, z)) for x, y in outer]
    vi = [bm.verts.new((x, y, z)) for x, y in inner]
    for i in range(len(vo)):
        j = (i + 1) % len(vo)
        bm.faces.new((vo[i], vo[j], vi[j], vi[i]))
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(flat(color))
    return bpy.data.objects.new(name, mesh)


glyph_cache = {}


def glyph(text, color):
    """Schriftzeichen als Mesh, auf seine Mitte zentriert und auf Hoehe 1 normiert."""
    key = (text,) + tuple(color)
    if key not in glyph_cache:
        cu = bpy.data.curves.new("txt", "FONT")
        cu.body = text
        cu.font = glyph_cache["font"]
        obj = link(bpy.data.objects.new("txt", cu))
        dg = bpy.context.evaluated_depsgraph_get()
        mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
        bpy.data.objects.remove(obj, do_unlink=True)
        xs = [v.co.x for v in mesh.vertices]
        ys = [v.co.y for v in mesh.vertices]
        cx, cy, hgt = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, max(ys) - min(ys)
        for v in mesh.vertices:
            v.co.x = (v.co.x - cx) / hgt
            v.co.y = (v.co.y - cy) / hgt
        mesh.materials.append(flat(color))
        glyph_cache[key] = mesh
    return glyph_cache[key]


def place(mesh, pos, size, z, flip=False, squeeze=1.0):
    obj = link(bpy.data.objects.new("g", mesh))
    obj.location = (pos.x, pos.y, z)
    obj.scale = (size * squeeze, size, 1)
    if flip:
        obj.rotation_euler = (0, 0, math.pi)
    return obj


# Anordnung der Symbole auf den Zahlenkarten: (Spalte -1/0/1, Hoehe -1..1)
T = 1.0
PIPS = {
    2: [(0, T), (0, -T)],
    3: [(0, T), (0, 0), (0, -T)],
    4: [(-1, T), (1, T), (-1, -T), (1, -T)],
    5: [(-1, T), (1, T), (0, 0), (-1, -T), (1, -T)],
    6: [(-1, T), (1, T), (-1, 0), (1, 0), (-1, -T), (1, -T)],
    7: [(-1, T), (1, T), (0, T / 2), (-1, 0), (1, 0), (-1, -T), (1, -T)],
    8: [(-1, T), (1, T), (0, T / 2), (-1, 0), (1, 0), (0, -T / 2), (-1, -T), (1, -T)],
    9: [(-1, T), (1, T), (-1, T / 3), (1, T / 3), (0, 0), (-1, -T / 3), (1, -T / 3), (-1, -T), (1, -T)],
    10: [(-1, T), (1, T), (0, 2 * T / 3), (-1, T / 3), (1, T / 3), (-1, -T / 3), (1, -T / 3),
         (0, -2 * T / 3), (-1, -T), (1, -T)],
}

figures = {}


def figure(name, color):
    """Schachfigur der Sammlung, aufgerichtet zur Kamera (Figur-oben = Bild-oben)."""
    key = (name,) + tuple(color)
    if key not in figures:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(CHESS_MODELS, name + ".glb"))
        obj = [o for o in bpy.data.objects if o not in before and o.type == "MESH"][0]
        mesh = obj.data
        for o in [o for o in bpy.data.objects if o not in before]:
            bpy.data.objects.remove(o, do_unlink=True)
        mesh.materials.clear()
        mesh.materials.append(glossy(color, 0.28, 0.35))
        figures[key] = mesh
    return figures[key]


def court_card(center, rank, color):
    name, scale = {"B": ("knight", 0.64), "D": ("queen", 0.60), "K": ("king", 0.52)}[rank]
    tint = (0.62, 0.05, 0.07, 1) if color == RED else (0.07, 0.08, 0.11, 1)
    inner_w, inner_h = CW - 0.32, CH - 0.16
    link(polygon("panel", rounded_rect(inner_w, inner_h, 0.04), (0.93, 0.90, 0.82, 1), 0.002)).location = center
    link(outline("frame", inner_w, inner_h, 0.04, 0.012, color, 0.003)).location = center
    for flip in (False, True):
        obj = link(bpy.data.objects.new("fig", figure(name, tint)))
        # Blender-z (Figur oben) -> Bild-y; die Figur steht mit dem Fuss auf der Mittellinie
        rot = Matrix.Rotation(math.radians(90), 4, "X")
        if flip:
            rot = Matrix.Rotation(math.pi, 4, "Z") @ rot
        obj.matrix_world = Matrix.Translation(center + Vector((0, 0, 0.3))) @ rot @ Matrix.Scale(scale, 4)
    bar = link(polygon("bar", [(-inner_w / 2, -0.006), (inner_w / 2, -0.006), (inner_w / 2, 0.006), (-inner_w / 2, 0.006)],
                       color, 0.6))
    bar.location = center


def face_card(col, row):
    center = cell_center(col, row)
    suit, rank = SUITS[row], RANKS[col]
    color = RED if suit in "♦♥" else BLACK
    link(polygon("card", rounded_rect(CW, CH, CORNER), PAPER)).location = center
    link(outline("edge", CW, CH, CORNER, 0.008, (0.55, 0.55, 0.55, 1), 0.001)).location = center

    # Eckzeichen oben links und um 180 Grad gedreht unten rechts
    for flip in (False, True):
        s = -1 if flip else 1
        corner = center + Vector((s * (-CW / 2 + 0.085), s * (CH / 2 - 0.115), 0))
        place(glyph(rank, color), corner, 0.135, 0.7, flip, 0.72 if rank == "10" else 1.0)
        place(glyph(suit, color), corner + Vector((0, -s * 0.145, 0)), 0.095, 0.7, flip)

    if rank in "BDK":
        court_card(center, rank, color)
    elif rank == "A":
        place(glyph(suit, color), center, 0.52, 0.01)
    else:
        for cx, cy in PIPS[int(rank)]:
            pos = center + Vector((cx * 0.185, cy * 0.42, 0))
            place(glyph(suit, color), pos, 0.19, 0.01, flip=cy < 0)


def back_card(col, row):
    """Rueckseite in Grautoenen; das Spiel faerbt sie ein."""
    center = cell_center(col, row)
    link(polygon("card", rounded_rect(CW, CH, CORNER), (1, 1, 1, 1))).location = center
    link(polygon("field", rounded_rect(CW - 0.12, CH - 0.12, 0.035), (0.50, 0.50, 0.50, 1), 0.001)).location = center
    link(outline("line", CW - 0.20, CH - 0.20, 0.02, 0.012, (0.95, 0.95, 0.95, 1), 0.003)).location = center
    # Rautengitter
    diamond = glyph("♦", (0.72, 0.72, 0.72, 1))
    nx, ny = 6, 9
    for i in range(nx):
        for j in range(ny):
            for half in (0, 1):
                if half and (i == nx - 1 or j == ny - 1):
                    continue
                x = (i + 0.5 * half - (nx - 1) / 2) * 0.118
                y = (j + 0.5 * half - (ny - 1) / 2) * 0.118
                place(diamond, center + Vector((x, y, 0)), 0.10, 0.002)


def unknown_card(col, row):
    """Vorderseite einer Karte, deren Wert der Betrachter nicht kennt: Fragezeichen statt Bild."""
    center = cell_center(col, row)
    ink = (0.36, 0.40, 0.50, 1)
    link(polygon("card", rounded_rect(CW, CH, CORNER), PAPER)).location = center
    link(outline("edge", CW, CH, CORNER, 0.008, (0.55, 0.55, 0.55, 1), 0.001)).location = center
    link(outline("frame", CW - 0.32, CH - 0.16, 0.04, 0.012, ink, 0.003)).location = center
    place(glyph("?", ink), center, 0.56, 0.01)
    for flip in (False, True):
        s = -1 if flip else 1
        corner = center + Vector((s * (-CW / 2 + 0.085), s * (CH / 2 - 0.115), 0))
        place(glyph("?", ink), corner, 0.135, 0.7, flip)


def suit_symbol(col, row, symbol):
    """Farbsymbol allein in Weiss; das Spiel faerbt es ein."""
    place(glyph(symbol, (1, 1, 1, 1)), cell_center(col, row), 0.60, 0.001)


def render_atlas():
    reset_scene()
    glyph_cache.clear()
    figures.clear()
    glyph_cache["font"] = bpy.data.fonts.load(FONT)
    scene = bpy.context.scene

    for row in range(4):
        for col in range(13):
            face_card(col, row)
    back_card(0, 4)
    for i, s in enumerate(SUITS):
        suit_symbol(1 + i, 4, s)
    unknown_card(5, 4)

    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = ATLAS_W * PX
    cam_data.clip_end = 50
    cam = link(bpy.data.objects.new("cam", cam_data))
    cam.location = (0, 0, 10)
    scene.camera = cam

    # Licht nur fuer die Figuren; alles Flache leuchtet selbst
    for rot, energy in (((0.9, 0.0, 0.6), 3.2), ((0.5, 0.0, -1.2), 1.4)):
        ld = bpy.data.lights.new("sun", "SUN")
        ld.energy = energy
        ld.angle = 0.3
        link(bpy.data.objects.new("sun", ld)).rotation_euler = rot
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.55, 0.6, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    scene.world = world

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 3
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.resolution_x = ATLAS_W
    scene.render.resolution_y = ATLAS_H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.compression = 90
    scene.render.dither_intensity = 0.0  # Rauschen wuerde die PNG-Datei unnoetig aufblaehen
    scene.render.filepath = os.path.join(OUT_DIR, "cards.png")
    bpy.ops.render.render(write_still=True)
    print("Atlas:", scene.render.filepath)


# ---------------------------------------------------------------- Brett

def add_box(bm, center, size):
    m = Matrix.Translation(center) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.create_cube(bm, size=1.0, matrix=m)


def obj_from_bm(name, bm):
    mesh = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    return link(bpy.data.objects.new(name, mesh))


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


def join(obj, others):
    activate(obj)
    for o in others:
        o.select_set(True)
    bpy.ops.object.join()


def export(obj, name):
    activate(obj)
    path = os.path.join(MODEL_DIR, name + ".glb")
    kwargs = dict(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True)
    try:
        bpy.ops.export_scene.gltf(**kwargs, export_materials="NONE")
    except TypeError:
        bpy.ops.export_scene.gltf(**kwargs)
    print("exportiert:", path, len(obj.data.polygons), "Polygone")


def make_board():
    """Spielflaeche: Platte in der Rahmenoeffnung, Oberseite bei z = 0."""
    bm = bmesh.new()
    add_box(bm, (0, 0, -0.05), (BOARD_W, BOARD_D, 0.1))
    return obj_from_bm("board", bm)


def add_ring(bm, pts_outer, pts_inner, z0, z1):
    """Band zwischen zwei gleich langen Linienzuegen, als flacher Koerper von z0 bis z1."""
    n = len(pts_outer)
    lo = [bm.verts.new((x, y, z0)) for x, y in pts_outer]
    li = [bm.verts.new((x, y, z0)) for x, y in pts_inner]
    uo = [bm.verts.new((x, y, z1)) for x, y in pts_outer]
    ui = [bm.verts.new((x, y, z1)) for x, y in pts_inner]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((uo[i], uo[j], ui[j], ui[i]))   # oben
        bm.faces.new((lo[i], lo[j], uo[j], uo[i]))   # aussen
        bm.faces.new((li[j], li[i], ui[i], ui[j]))   # innen


def rect_ring(bm, cx, cy, w, h, r, width, z0, z1):
    outer = [(cx + x, cy + y) for x, y in rounded_rect(w, h, r)]
    inner = [(cx + x, cy + y) for x, y in rounded_rect(w - 2 * width, h - 2 * width, max(r - width, 0.01))]
    add_ring(bm, outer, inner, z0, z1)


def make_inlay():
    """Einlagen, knapp ueber der Flaeche, in die sie eingelassen wirken."""
    bm = bmesh.new()
    z0, z1 = -0.01, 0.003
    # Zierlinie um die Spielflaeche, doppelt
    rect_ring(bm, 0, 0, BOARD_W - 0.36, BOARD_D - 0.36, 0.22, 0.045, z0, z1)
    rect_ring(bm, 0, 0, BOARD_W - 0.56, BOARD_D - 0.56, 0.14, 0.015, z0, z1)
    # Plaetze fuer Talon und Ablage
    for x in (STOCK_X, PILE_X):
        rect_ring(bm, x, 0, CW + 0.20, CH + 0.20, CORNER + 0.10, 0.035, z0, z1)
    # Wunschfeld: Doppelring
    for radius, width in ((WISH_R, 0.035), (WISH_R - 0.07, 0.012)):
        circle = [(math.cos(math.radians(a)), math.sin(math.radians(a))) for a in range(0, 360, 6)]
        add_ring(bm, [(WISH_X + radius * x, radius * y) for x, y in circle],
                 [(WISH_X + (radius - width) * x, (radius - width) * y) for x, y in circle], z0, z1)
    # kleine Rauten in den Ecken der Zierlinie und links als Gegengewicht zum Wunschfeld
    def diamond(cx, cy, size):
        add_ring(bm, [(cx + size, cy), (cx, cy + size), (cx - size, cy), (cx, cy - size)],
                 [(cx + 0.001, cy), (cx, cy + 0.001), (cx - 0.001, cy), (cx, cy - 0.001)], z0, z1)
    for sx in (-1, 1):
        for sy in (-1, 1):
            diamond(sx * (BOARD_W / 2 - 0.62), sy * (BOARD_D / 2 - 0.62), 0.085)
    for dy in (-0.32, 0, 0.32):
        diamond(-WISH_X, dy, 0.10 if dy == 0 else 0.06)
    # Baender an den Sockeln: auf der senkrechten Wand zur Spielflaeche und auf der Stufe vor den Karten
    h = RACK_SLOPE * math.sin(RACK_ANGLE)
    wall = BOARD_D / 2 + RACK_GAP
    foot = wall + RACK_SLOPE * math.cos(RACK_ANGLE)
    for side in (-1, 1):
        add_box(bm, (0, side * (wall - 0.002), FRAME_TOP + h * 0.55), (RACK_LEN - 0.9, 0.008, 0.035))
        add_box(bm, (0, side * (foot + 0.30), FRAME_TOP + 0.001), (RACK_LEN - 0.9, 0.035, 0.008))
        add_box(bm, (side * (BOARD_W / 2 + FRAME_W / 2), 0, FRAME_TOP + 0.001), (0.035, BOARD_D - 0.6, 0.008))
    o = obj_from_bm("inlay", bm)
    finish_shading(o, 30)
    return o


def make_frame():
    """Rahmen um die Spielflaeche mit Fuss; vorn und hinten verbreitert, darauf die Kartensockel."""
    sx, sy = BOARD_W + 2 * FRAME_W, BOARD_D + 2 * RACK_D
    bottom = -0.30
    bm = bmesh.new()
    add_box(bm, (0, 0, (FRAME_TOP + bottom) / 2), (sx, sy, FRAME_TOP - bottom))
    o = obj_from_bm("frame", bm)
    bmh = bmesh.new()
    add_box(bmh, (0, 0, 0), (BOARD_W, BOARD_D, 1.0))
    boolean(o, obj_from_bm("hole", bmh), "DIFFERENCE")
    bevel(o, 0.04, 3)
    parts = []
    # Keile: senkrechte Wand zur Spielflaeche, Schraege nach aussen; die Enden sind abgeschraegt
    h, b = RACK_SLOPE * math.sin(RACK_ANGLE), RACK_SLOPE * math.cos(RACK_ANGLE)
    wall = BOARD_D / 2 + RACK_GAP
    for side in (-1, 1):
        bmw = bmesh.new()
        tri = [(wall, FRAME_TOP - 0.02), (wall + b, FRAME_TOP - 0.02), (wall, FRAME_TOP + h)]  # (y, z)
        ends = []
        for x in (-RACK_LEN / 2, RACK_LEN / 2):
            ends.append([bmw.verts.new((x if z < FRAME_TOP else x * (1 - 0.035), side * y, z)) for y, z in tri])
        left, right = ends
        bmw.faces.new(left)
        bmw.faces.new(right)
        for i in range(3):
            j = (i + 1) % 3
            bmw.faces.new((left[i], left[j], right[j], right[i]))
        wedge = obj_from_bm("wedge", bmw)
        bevel(wedge, 0.022, 3)
        parts.append(wedge)
    # Fuss
    bmb = bmesh.new()
    add_box(bmb, (0, 0, bottom - 0.03), (sx + 0.3, sy + 0.3, 0.1))
    base = obj_from_bm("base", bmb)
    bevel(base, 0.03, 2)
    parts.append(base)
    join(o, parts)
    finish_shading(o, 30)
    return o


def main():
    if "--no-atlas" not in argv:
        render_atlas()
    for name, fn in (("board", make_board), ("inlay", make_inlay), ("frame", make_frame)):
        reset_scene()
        export(fn(), name)


main()
