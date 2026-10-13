# Erzeugt das Anwendungs-Icon reproduzierbar mit Blender.
#
#   blender --background --factory-startup --python blender/make_icon.py -- <projektverzeichnis>
#
# Ausgabe: assets/icon.png (256x256, gerendert mit Cycles)
#
# Das Icon zeigt je ein Stueck aus der Sammlung: den Schachkoenig, eine Dame
# aus dem Damespiel und ein Ass aus dem Kartensatz. Es verwendet die fertigen
# Assets der Spiele und muss deshalb nach deren Skripten laufen.

import bpy
import bmesh
import math
import os
import sys
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.abspath(argv[0] if argv else os.path.join(os.path.dirname(__file__), ".."))
GAMES = os.path.join(ROOT, "assets", "games")
ICON_PATH = os.path.join(ROOT, "assets", "icon.png")

# Kartenatlas, siehe make_maumau_assets.py
ATLAS_W, ATLAS_H = 4096, 2048
CELL_W, CELL_H = 312, 408
CARD_W, CARD_H = 292, 400
ACE = (0, 3)  # Spalte, Zeile: Pik-Ass


def material(name, color, roughness=0.3, metallic=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = color
    b.inputs["Roughness"].default_value = roughness
    b.inputs["Metallic"].default_value = metallic
    return m


def load_model(path, mat):
    """glTF-Modell laden (steht danach mit der Unterseite auf z = 0) und einfaerben."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    obj = [o for o in bpy.data.objects if o not in before and o.type == "MESH"][0]
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def height(obj):
    return max((obj.matrix_world @ Vector(c)).z for c in obj.bound_box)


def make_card(h):
    """Stehende Karte der Hoehe h, Vorderseite nach -y; das Bild kommt aus dem Atlas."""
    w = h * CARD_W / CARD_H
    bm = bmesh.new()
    verts = [bm.verts.new(p) for p in ((-w / 2, 0, 0), (w / 2, 0, 0), (w / 2, 0, h), (-w / 2, 0, h))]
    face = bm.faces.new(verts)
    uv = bm.loops.layers.uv.new()
    x0 = (ACE[0] * CELL_W + (CELL_W - CARD_W) / 2) / ATLAS_W
    y1 = 1 - (ACE[1] * CELL_H + (CELL_H - CARD_H) / 2) / ATLAS_H
    x1, y0 = x0 + CARD_W / ATLAS_W, y1 - CARD_H / ATLAS_H
    for loop, co in zip(face.loops, ((x0, y0), (x1, y0), (x1, y1), (x0, y1))):
        loop[uv].uv = co
    mesh = bpy.data.meshes.new("card")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("card", mesh)
    bpy.context.scene.collection.objects.link(obj)

    m = bpy.data.materials.new("card")
    m.use_nodes = True
    nt = m.node_tree
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(GAMES, "maumau", "cards.png"))
    b = nt.nodes.get("Principled BSDF")
    b.inputs["Roughness"].default_value = 0.45
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], b.inputs["Alpha"])
    mesh.materials.append(m)
    return obj


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene

    king = load_model(os.path.join(GAMES, "chess", "models", "king.glb"),
                      material("ivory", (0.86, 0.78, 0.60, 1), 0.25))
    lady = load_model(os.path.join(GAMES, "checkers", "models", "king.glb"),
                      material("red", (0.50, 0.05, 0.05, 1), 0.22))
    kh = height(king)
    card = make_card(kh * 1.08)

    # Karte hinten, leicht gedreht und zurueckgelehnt; Koenig rechts davor, Dame links vorn
    card.location = (-kh * 0.20, kh * 0.34, 0)
    card.rotation_euler = (math.radians(-9), 0, math.radians(-14))
    king.location = (kh * 0.26, 0, 0)
    s = kh * 0.54 / (2 * 0.37)  # Damestein: Durchmesser gut die halbe Koenigshoehe
    lady.scale = (s, s, s)
    lady.location = (-kh * 0.25, -kh * 0.34, 0)

    cam_data = bpy.data.cameras.new("cam")
    cam_data.lens = 70
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (kh * 0.15, -kh * 3.5, kh * 1.45)
    target = Vector((-kh * 0.02, 0, kh * 0.50))
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    for loc, energy, size in (((-2, -2, 3), 500, 1.5), ((2.5, -1, 1.5), 250, 1.0), ((0, 3, 2), 300, 1.0)):
        ld = bpy.data.lights.new("l", "AREA")
        ld.energy = energy * kh * kh * 0.22
        ld.size = size * kh
        lo = bpy.data.objects.new("l", ld)
        lo.location = Vector(loc) * kh
        lo.rotation_euler = (Vector((0, 0, 0.5 * kh)) - lo.location).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lo)

    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.10, 0.11, 0.14, 1)
    scene.world = world

    scene.render.engine = "CYCLES"
    scene.cycles.samples = 96
    scene.cycles.device = "CPU"
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.resolution_x = 256
    scene.render.resolution_y = 256
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = ICON_PATH
    bpy.ops.render.render(write_still=True)
    print("Icon:", ICON_PATH)


main()
