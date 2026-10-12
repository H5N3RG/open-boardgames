# Erzeugt die 3D-Assets des Schachspiels und das Anwendungs-Icon reproduzierbar mit Blender.
#
#   blender --background --factory-startup --python blender/make_chess_assets.py -- <projektverzeichnis>
#
# Ausgabe:
#   assets/games/chess/models/{pawn,knight,bishop,rook,queen,king,frame}.glb
#   assets/icon.png   (256x256 Icon, gerendert mit Cycles)
#
# Masseinheit: 1.0 = Kantenlaenge eines Feldes. Figuren stehen mit dem Fuss auf z=0.

import bpy
import bmesh
import math
import os
import sys
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.abspath(argv[0] if argv else os.path.join(os.path.dirname(__file__), ".."))
MODEL_DIR = os.path.join(ROOT, "assets", "games", "chess", "models")
ICON_PATH = os.path.join(ROOT, "assets", "icon.png")
os.makedirs(MODEL_DIR, exist_ok=True)

SEGMENTS = 48


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def arc(cz, radius, a0, a1, n=10, cr=0.0):
    """Kreisbogen im Profil (r, z): Mittelpunkt (cr, cz), Winkel in Grad."""
    pts = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        pts.append((cr + radius * math.cos(a), cz + radius * math.sin(a)))
    return pts


def base_profile(rb):
    return [(0.0, 0.0), (rb, 0.0), (rb, 0.035), (rb - 0.015, 0.05),
            (rb - 0.03, 0.065), (rb - 0.055, 0.08), (rb - 0.06, 0.10)]


def lathe(bm, profile, segments=SEGMENTS):
    """Rotiert ein (r, z)-Profil um die Z-Achse."""
    verts = [bm.verts.new((r, 0.0, z)) for r, z in profile]
    edges = [bm.edges.new((verts[i], verts[i + 1])) for i in range(len(verts) - 1)]
    bmesh.ops.spin(bm, geom=verts + edges, cent=(0, 0, 0), axis=(0, 0, 1),
                   angle=2 * math.pi, steps=segments, use_merge=True)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)


def add_sphere(bm, center, radius, segs=16, rings=10):
    m = Matrix.Translation(center)
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=rings,
                              radius=radius, matrix=m)


def add_box(bm, center, size):
    m = Matrix.Translation(center) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.create_cube(bm, size=1.0, matrix=m)


def obj_from_bm(name, bm):
    mesh = bpy.data.meshes.new(name)
    # Lathe/Extrude erzeugen teils nach innen zeigende Flaechen -> konsistent nach aussen drehen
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


def boolean_cut(obj, cutters):
    activate(obj)
    for i, c in enumerate(cutters):
        mod = obj.modifiers.new(f"cut{i}", "BOOLEAN")
        mod.operation = "DIFFERENCE"
        mod.object = c
        try:
            mod.solver = "EXACT"
        except TypeError:
            pass
        bpy.ops.object.modifier_apply(modifier=mod.name)
        bpy.data.objects.remove(c, do_unlink=True)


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


def box_cutter(name, center, size, rot_y=0.0):
    bm = bmesh.new()
    add_box(bm, (0, 0, 0), size)
    o = obj_from_bm(name, bm)
    o.location = center
    o.rotation_euler = (0.0, rot_y, 0.0)
    bpy.context.view_layer.update()
    activate(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return o


# ---------------------------------------------------------------- Figuren

def make_pawn():
    bm = bmesh.new()
    prof = base_profile(0.27) + [(0.17, 0.12), (0.14, 0.15), (0.10, 0.27), (0.085, 0.33),
                                 (0.14, 0.345), (0.14, 0.37), (0.06, 0.385)]
    prof += arc(0.46, 0.095, -50, 90, 12)
    prof[-1] = (0.0, prof[-1][1])
    lathe(bm, prof)
    o = obj_from_bm("pawn", bm)
    finish_shading(o)
    return o


def make_rook():
    bm = bmesh.new()
    prof = base_profile(0.31) + [(0.21, 0.12), (0.18, 0.16), (0.155, 0.45), (0.21, 0.48),
                                 (0.21, 0.50), (0.19, 0.515), (0.20, 0.53), (0.20, 0.67),
                                 (0.145, 0.67), (0.145, 0.62), (0.0, 0.62)]
    lathe(bm, prof)
    o = obj_from_bm("rook", bm)
    cutters = []
    for i in range(3):
        c = box_cutter(f"rc{i}", (0, 0, 0.66), (0.6, 0.065, 0.1))
        c.rotation_euler = (0, 0, math.radians(60 * i))
        bpy.context.view_layer.update()
        activate(c)
        bpy.ops.object.transform_apply(rotation=True)
        cutters.append(c)
    boolean_cut(o, cutters)
    finish_shading(o)
    return o


def make_bishop():
    bm = bmesh.new()
    prof = base_profile(0.29) + [(0.19, 0.12), (0.16, 0.16), (0.105, 0.40), (0.17, 0.425),
                                 (0.17, 0.45), (0.10, 0.47), (0.115, 0.50), (0.135, 0.55),
                                 (0.135, 0.60), (0.115, 0.65), (0.08, 0.70), (0.03, 0.735)]
    prof += arc(0.775, 0.042, -60, 90, 8)
    prof[-1] = (0.0, prof[-1][1])
    lathe(bm, prof)
    o = obj_from_bm("bishop", bm)
    slit = box_cutter("slit", (0.075, 0, 0.635), (0.028, 0.5, 0.22), rot_y=math.radians(-40))
    boolean_cut(o, [slit])
    finish_shading(o)
    return o


def make_queen():
    bm = bmesh.new()
    prof = base_profile(0.32) + [(0.21, 0.12), (0.17, 0.16), (0.11, 0.50), (0.19, 0.53),
                                 (0.19, 0.555), (0.12, 0.575), (0.13, 0.60), (0.16, 0.72),
                                 (0.185, 0.80), (0.15, 0.805), (0.10, 0.79), (0.05, 0.80),
                                 (0.0, 0.81)]
    lathe(bm, prof)
    for i in range(9):
        a = 2 * math.pi * i / 9
        add_sphere(bm, (0.168 * math.cos(a), 0.168 * math.sin(a), 0.815), 0.03, 10, 6)
    add_sphere(bm, (0, 0, 0.865), 0.055, 16, 10)
    o = obj_from_bm("queen", bm)
    finish_shading(o)
    return o


def make_king():
    bm = bmesh.new()
    prof = base_profile(0.33) + [(0.22, 0.12), (0.18, 0.16), (0.12, 0.56), (0.20, 0.59),
                                 (0.20, 0.615), (0.13, 0.635), (0.14, 0.66), (0.17, 0.80),
                                 (0.17, 0.82), (0.10, 0.84), (0.06, 0.865), (0.0, 0.87)]
    lathe(bm, prof)
    o = obj_from_bm("king", bm)
    bmc = bmesh.new()
    add_box(bmc, (0, 0, 0.95), (0.055, 0.055, 0.19))
    add_box(bmc, (0, 0, 0.97), (0.16, 0.055, 0.055))
    cross = obj_from_bm("cross", bmc)
    bevel(cross, 0.008, 2)
    # zusammenfuegen
    activate(o)
    cross.select_set(True)
    bpy.ops.object.join()
    finish_shading(o)
    return o


def make_knight():
    bm = bmesh.new()
    prof = base_profile(0.31) + [(0.21, 0.12), (0.19, 0.16), (0.175, 0.20), (0.0, 0.20)]
    lathe(bm, prof)
    o = obj_from_bm("knight", bm)

    # Pferdekopf: Silhouette (x = vorn, z = oben), extrudiert entlang y
    sil = [(-0.17, 0.17), (0.16, 0.17), (0.12, 0.29), (0.10, 0.36), (0.16, 0.42),
           (0.25, 0.46), (0.30, 0.50), (0.30, 0.55), (0.26, 0.58), (0.17, 0.60),
           (0.11, 0.66), (0.08, 0.73), (0.05, 0.70), (0.02, 0.79), (-0.04, 0.73),
           (-0.10, 0.68), (-0.15, 0.62), (-0.19, 0.52), (-0.21, 0.40), (-0.20, 0.27)]
    half = 0.085
    bmh = bmesh.new()
    vs = [bmh.verts.new((x, -half, z)) for x, z in sil]
    face = bmh.faces.new(vs)
    ret = bmesh.ops.extrude_face_region(bmh, geom=[face])
    new_verts = [e for e in ret["geom"] if isinstance(e, bmesh.types.BMVert)]
    bmesh.ops.translate(bmh, verts=new_verts, vec=(0, 2 * half, 0))
    # Schnauze verjuengen
    for v in bmh.verts:
        if v.co.x > 0.05:
            v.co.y *= max(0.62, 1.0 - (v.co.x - 0.05) * 1.5)
    bmesh.ops.recalc_face_normals(bmh, faces=bmh.faces)
    bmesh.ops.triangulate(bmh, faces=bmh.faces)
    head = obj_from_bm("head", bmh)
    bevel(head, 0.022, 3, angle=50)
    # Auge und Maehne als kleine Details
    bmd = bmesh.new()
    for s in (-1, 1):
        add_sphere(bmd, (0.13, s * 0.062, 0.53), 0.022, 10, 6)
    for i in range(6):
        t = i / 5
        add_box(bmd, (-0.08 - 0.10 * t, 0, 0.70 - 0.30 * t), (0.05, 0.05, 0.07))
    det = obj_from_bm("detail", bmd)
    activate(o)
    head.select_set(True)
    det.select_set(True)
    bpy.ops.object.join()
    finish_shading(o, 45)
    return o


def make_frame():
    """Brettrahmen: Oberkante bei z=0.02, Innenoeffnung 8x8."""
    bm = bmesh.new()
    add_box(bm, (0, 0, -0.14), (9.0, 9.0, 0.32))
    o = obj_from_bm("frame", bm)
    hole = box_cutter("hole", (0, 0, 0.0), (8.0, 8.0, 0.6))
    boolean_cut(o, [hole])
    bevel(o, 0.05, 3)
    # Sockel
    bmb = bmesh.new()
    add_box(bmb, (0, 0, -0.33), (9.3, 9.3, 0.1))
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


# ---------------------------------------------------------------- Icon

def render_icon():
    reset_scene()
    king = make_king()
    pawn = make_pawn()
    king.location = (0.18, 0.0, 0)
    pawn.location = (-0.30, -0.25, 0)

    gold = bpy.data.materials.new("gold")
    gold.use_nodes = True
    bsdf = gold.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.95, 0.72, 0.30, 1)
    bsdf.inputs["Metallic"].default_value = 0.6
    bsdf.inputs["Roughness"].default_value = 0.28
    dark = bpy.data.materials.new("dark")
    dark.use_nodes = True
    b2 = dark.node_tree.nodes.get("Principled BSDF")
    b2.inputs["Base Color"].default_value = (0.05, 0.05, 0.07, 1)
    b2.inputs["Roughness"].default_value = 0.2
    king.data.materials.append(gold)
    pawn.data.materials.append(dark)

    scene = bpy.context.scene
    cam_data = bpy.data.cameras.new("cam")
    cam_data.lens = 70
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (0.0, -3.4, 1.55)
    target = Vector((-0.05, 0, 0.50))
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    for loc, energy, size in (((-2, -2, 3), 500, 1.5), ((2.5, -1, 1.5), 250, 1.0), ((0, 3, 2), 300, 1.0)):
        ld = bpy.data.lights.new("l", "AREA")
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new("l", ld)
        lo.location = loc
        lo.rotation_euler = (Vector((0, 0, 0.5)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lo)

    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.15, 0.17, 0.22, 1)
    scene.world = world

    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.cycles.device = "CPU"
    scene.render.film_transparent = True
    scene.render.resolution_x = 256
    scene.render.resolution_y = 256
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = ICON_PATH
    bpy.ops.render.render(write_still=True)
    print("Icon:", ICON_PATH)


def main():
    for name, fn in (("pawn", make_pawn), ("knight", make_knight), ("bishop", make_bishop),
                     ("rook", make_rook), ("queen", make_queen), ("king", make_king),
                     ("frame", make_frame)):
        reset_scene()
        export(fn(), name)
    if "--no-icon" not in argv:
        render_icon()


main()
