#!/usr/bin/env python3
"""Vordergrund des Launcher-Icons aus dem Anwendungs-Icon erzeugen.

Android beschneidet adaptive Icons je nach Geraet (Kreis, abgerundetes
Quadrat); sicher sichtbar ist nur die Mitte. Das Icon wird deshalb verkleinert
in die Mitte einer transparenten 432-px-Flaeche gesetzt.

Aufruf aus der Repo-Wurzel:  python3 android/icon/make_launcher_icon.py
"""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
CANVAS = 432   # 108 dp bei xxxhdpi
INNER = 264    # 66 dp: der Bereich, den keine Maske beschneidet

icon = Image.open(ROOT / "assets/icon.png").convert("RGBA").resize((INNER, INNER), Image.LANCZOS)
canvas = Image.new("RGBA", (CANVAS, CANVAS), (0, 0, 0, 0))
canvas.alpha_composite(icon, ((CANVAS - INNER) // 2, (CANVAS - INNER) // 2))
out = ROOT / "android/app/src/main/res/drawable/ic_launcher_foreground.png"
canvas.save(out, optimize=True)
print(out)
