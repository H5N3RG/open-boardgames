#!/usr/bin/env python3
"""Generiert das 3D-Schach-App-Icon: weisser Koenig links-mittig,
schwarzer Bauer rechts aussen.

Ausgaben (Repo-relativ zu android/icon/):
  icon.svg                    - volles Artwork (Vorschau, Store)
  ../app/src/main/res/drawable/ic_launcher_foreground.xml - Vektor Foreground
Vollflaechiger Hintergrund ist @color/ic_launcher_background (#12141C,
UX-Grundfarbe); Vordergrund nutzt nur Flach-Farben + Transluz logical,
damit SVG und VectorDrawable optisch identisch sind.
"""
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 512          # SVG-Artboard
VBOX = 108.0        # Adaptive-Icon-Foreground-Viewport
K = VBOX / SIZE     # Skalierung SVG -> Vector

# Figurprofile als (radius, hoehe), y=0 Basis. Lathe-Prinzip wie Blender-Skript.
KING = [
    (1.00, 0.00), (1.00, 0.05), (0.90, 0.08), (0.84, 0.11), (0.86, 0.14),
    (0.80, 0.17), (0.68, 0.22), (0.62, 0.30), (0.58, 0.40), (0.54, 0.50),
    (0.51, 0.56), (0.62, 0.60), (0.63, 0.63), (0.48, 0.66), (0.40, 0.69),
    (0.38, 0.72), (0.50, 0.75), (0.51, 0.78), (0.40, 0.80), (0.38, 0.83),
    (0.44, 0.86), (0.44, 0.89), (0.36, 0.92), (0.22, 0.945), (0.00, 0.955),
]
KING_TOP = 1.14          # inkl. Kreuz
CROSS_W = 0.070          # halbe Breite Vertikalbalken (in r-Einheiten)
CROSS_Y0, CROSS_Y1 = 0.93, 1.14
BAR_W = 0.20             # halbe Breite Querbalken
BAR_Y0, BAR_Y1 = 1.02, 1.075

PAWN = [
    (1.00, 0.00), (1.00, 0.07), (0.82, 0.12), (0.72, 0.16), (0.60, 0.22),
    (0.48, 0.34), (0.42, 0.46), (0.52, 0.54), (0.54, 0.60), (0.40, 0.65),
    (0.34, 0.70),
]
PAWN_BALL_CY, PAWN_BALL_R = 0.88, 0.34
PAWN_TOP = 1.22

# Platzierung (SVG-px, Baseline y=400)
KING_CX, KING_H, KING_HW = 215.0, 300.0, 66.0
PAWN_CX, PAWN_H, PAWN_HW = 360.0, 160.0, 42.0
BASE_Y = 408.0


def smooth_path(pts, iters=4):
    """Chaikin-Glaettung: rueckt Ecken ab, schwingt nie ueber (keine Kratzer).
    Gibt SVG-Pfad aus L-Segmenten zurueck (bei Icon-Groessen glatt)."""
    for _ in range(iters):
        out = [pts[0]]
        for a, b in zip(pts, pts[1:]):
            out.append((0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]))
            out.append((0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1]))
        out.append(pts[-1])
        pts = out
    return "M " + " L ".join(f"{x:.1f} {y:.1f}" for x, y in pts)


def silhouette(profile, cx, h, hw, top):
    """Symmetrische Silhouette: links hoch, ueber die Kuppe, rechts runter."""
    s = h / top
    left = [(cx - r * hw, BASE_Y - y * s) for r, y in profile]
    right = [(cx + r * hw, BASE_Y - y * s) for r, y in reversed(profile)]
    # Bodenlinie schliessen
    d = smooth_path(left)
    d += f" L {right[0][0]:.1f} {right[0][1]:.1f} "
    d += smooth_path(right)[1:]  # ohne zweites M
    d += f" L {left[0][0]:.1f} {left[0][1]:.1f} Z"
    return d


def rounded_bar(cx, hw_px, y0, y1, rad):
    x0, x1 = cx - hw_px, cx + hw_px
    return (f"M {x0:.2f} {y0 + rad:.2f} Q {x0:.2f} {y0:.2f} {x0 + rad:.2f} {y0:.2f} "
            f"L {x1 - rad:.2f} {y0:.2f} Q {x1:.2f} {y0:.2f} {x1:.2f} {y0 + rad:.2f} "
            f"L {x1:.2f} {y1 - rad:.2f} Q {x1:.2f} {y1:.2f} {x1 - rad:.2f} {y1:.2f} "
            f"L {x0 + rad:.2f} {y1:.2f} Q {x0:.2f} {y1:.2f} {x0:.2f} {y1 - rad:.2f} Z")


def king_paths():
    s = KING_H / KING_TOP
    body = silhouette(KING, KING_CX, KING_H, KING_HW, KING_TOP)
    v = rounded_bar(KING_CX, CROSS_W * KING_HW / 1.0 * (KING_HW / KING_HW),
                    BASE_Y - CROSS_Y1 * s, BASE_Y - CROSS_Y0 * s, 4)
    # Kreuzbalken etwas breiter: Skala auf r-Einheiten
    hb = rounded_bar(KING_CX, BAR_W * KING_HW, BASE_Y - BAR_Y1 * s, BASE_Y - BAR_Y0 * s, 4)
    return body, v, hb


def pawn_paths():
    s = PAWN_H / PAWN_TOP
    body = silhouette(PAWN, PAWN_CX, PAWN_H, PAWN_HW, PAWN_TOP)
    bcx, bcy = PAWN_CX, BASE_Y - PAWN_BALL_CY * s
    br = PAWN_BALL_R * s
    ball = (f"M {bcx - br:.2f} {bcy:.2f} A {br:.2f} {br:.2f} 0 1 0 {bcx + br:.2f} {bcy:.2f} "
            f"A {br:.2f} {br:.2f} 0 1 0 {bcx - br:.2f} {bcy:.2f} Z")
    return body, ball


def scale_path_for_vector(d):
    """Skaliert alle Zahlen im Pfad von 512 auf 108 (nur fuer reine Zahlen-Pfade)."""
    import re
    def rep(m):
        return f"{float(m.group(0)) * K:.2f}"
    return re.sub(r"-?\d+\.\d+", rep, d)


def main():
    k_body, k_v, k_h = king_paths()
    p_body, p_ball = pawn_paths()
    flat = os.environ.get("FLAT", "") != ""  # Vorschau des Vektor-Foregrounds

    # Schattengrenze leicht rechts der Mitte: Licht dominiert, kein "Riss".
    ks = KING_CX + KING_HW * 0.18
    ps = PAWN_CX + PAWN_HW * 0.18
    shade_k = f"M {ks:.2f} {BASE_Y - KING_H - 20:.2f} L {SIZE:.2f} {BASE_Y - KING_H - 20:.2f} L {SIZE:.2f} {BASE_Y + 20:.2f} L {ks:.2f} {BASE_Y + 20:.2f} Z"
    light_k = f"M {KING_CX - KING_HW:.2f} {BASE_Y - KING_H - 20:.2f} L {ks:.2f} {BASE_Y - KING_H - 20:.2f} L {ks:.2f} {BASE_Y + 20:.2f} L {KING_CX - KING_HW:.2f} {BASE_Y + 20:.2f} Z"
    glow_rect = "" if flat else f'<rect width="{SIZE}" height="{SIZE}" fill="url(#glow)"/>'
    shade_p = f"M {ps:.2f} {BASE_Y - PAWN_H - 20:.2f} L {SIZE:.2f} {BASE_Y - PAWN_H - 20:.2f} L {SIZE:.2f} {BASE_Y + 20:.2f} L {ps:.2f} {BASE_Y + 20:.2f} Z"
    light_p = f"M {PAWN_CX - PAWN_HW:.2f} {BASE_Y - PAWN_H - 20:.2f} L {ps:.2f} {BASE_Y - PAWN_H - 20:.2f} L {ps:.2f} {BASE_Y + 20:.2f} L {PAWN_CX - PAWN_HW:.2f} {BASE_Y + 20:.2f} Z"

    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}" width="{SIZE}" height="{SIZE}">
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#232A3D"/>
      <stop offset="1" stop-color="#101319"/>
    </linearGradient>
    <radialGradient id="glow" cx="0.42" cy="0.42" r="0.45">
      <stop offset="0" stop-color="#FFDE3C" stop-opacity="0.20"/>
      <stop offset="1" stop-color="#FFDE3C" stop-opacity="0"/>
    </radialGradient>
    <filter id="soft" x="-40%" y="-40%" width="180%" height="180%">
      <feGaussianBlur stdDeviation="10"/>
    </filter>
    <clipPath id="clipK"><path d="{k_body}"/></clipPath>
    <clipPath id="clipP"><path d="{p_body} {p_ball}"/></clipPath>
  </defs>
  <rect width="{SIZE}" height="{SIZE}" fill="{'#12141C' if flat else 'url(#bg)'}"/>
  {glow_rect}
  <ellipse cx="{KING_CX:.0f}" cy="{BASE_Y + 8:.0f}" rx="{KING_HW * 1.2:.0f}" ry="15" fill="#000" opacity="0.45"{"" if flat else ' filter="url(#soft)"'}/>
  <ellipse cx="{PAWN_CX:.0f}" cy="{BASE_Y + 8:.0f}" rx="{PAWN_HW * 1.2:.0f}" ry="11" fill="#000" opacity="0.45"{"" if flat else ' filter="url(#soft)"'}/>
  <g stroke="#0B0D13" stroke-width="4" stroke-opacity="0.85" stroke-linejoin="round">
    <path d="{k_body}" fill="#F2E8D0"/>
    <path d="{k_v}" fill="#F2E8D0"/>
    <path d="{k_h}" fill="#F2E8D0"/>
  </g>
  <g clip-path="url(#clipK)">
    <path d="{shade_k}" fill="#7A6A45" opacity="0.30"/>
    <path d="{light_k}" fill="#FFFFFF" opacity="0.50"/>
  </g>
  <g stroke="#0B0D13" stroke-width="4" stroke-opacity="0.9" stroke-linejoin="round">
    <path d="{p_ball}" fill="#3A3533"/>
    <path d="{p_body}" fill="#3A3533"/>
  </g>
  <g clip-path="url(#clipP)">
    <path d="{shade_p}" fill="#000000" opacity="0.35"/>
    <path d="{light_p}" fill="#CFC6B4" opacity="0.35"/>
  </g>
</svg>
"""
    with open(os.path.join(HERE, "icon.svg"), "w") as f:
        f.write(svg)

    # VectorDrawable: gleiche Pfade, auf 108 skaliert, ohne Filter/Gradienten.
    vk = lambda d: scale_path_for_vector(d)

    def ellipse(cx, cy, rx, ry):
        return (f"M {cx * K:.2f} {cy * K:.2f} "
                f"A {rx * K:.2f} {ry * K:.2f} 0 1 0 {(cx + 2 * rx) * K:.2f} {cy * K:.2f} "
                f"A {rx * K:.2f} {ry * K:.2f} 0 1 0 {cx * K:.2f} {cy * K:.2f} Z")

    vec = f"""<vector xmlns:android="http://schemas.android.com/apk/res/android"
    android:width="108dp"
    android:height="108dp"
    android:viewportWidth="108"
    android:viewportHeight="108">
    <path android:pathData="{ellipse(KING_CX - KING_HW * 1.2, BASE_Y + 8, KING_HW * 2.4, 15)}" android:fillColor="#000000" android:fillAlpha="0.45" />
    <path android:pathData="{ellipse(PAWN_CX - PAWN_HW * 1.2, BASE_Y + 8, PAWN_HW * 2.4, 11)}" android:fillColor="#000000" android:fillAlpha="0.45" />
    <path android:pathData="{vk(k_body)}" android:fillColor="#F2E8D0"
        android:strokeColor="#0B0D13" android:strokeAlpha="0.85" android:strokeWidth="0.85" android:strokeLineJoin="round" />
    <path android:pathData="{vk(k_v)}" android:fillColor="#F2E8D0"
        android:strokeColor="#0B0D13" android:strokeAlpha="0.85" android:strokeWidth="0.85" android:strokeLineJoin="round" />
    <path android:pathData="{vk(k_h)}" android:fillColor="#F2E8D0"
        android:strokeColor="#0B0D13" android:strokeAlpha="0.85" android:strokeWidth="0.85" android:strokeLineJoin="round" />
    <group>
        <clip-path android:pathData="{vk(k_body)}" />
        <path android:pathData="{vk(shade_k)}" android:fillColor="#7A6A45" android:fillAlpha="0.3" />
        <path android:pathData="{vk(light_k)}" android:fillColor="#FFFFFF" android:fillAlpha="0.35" />
    </group>
    <path android:pathData="{vk(p_ball)}" android:fillColor="#3A3533"
        android:strokeColor="#0B0D13" android:strokeAlpha="0.9" android:strokeWidth="0.85" android:strokeLineJoin="round" />
    <path android:pathData="{vk(p_body)}" android:fillColor="#3A3533"
        android:strokeColor="#0B0D13" android:strokeAlpha="0.9" android:strokeWidth="0.85" android:strokeLineJoin="round" />
    <group>
        <clip-path android:pathData="{vk(p_body + ' ' + p_ball)}" />
        <path android:pathData="{vk(shade_p)}" android:fillColor="#000000" android:fillAlpha="0.35" />
        <path android:pathData="{vk(light_p)}" android:fillColor="#CFC6B4" android:fillAlpha="0.35" />
    </group>
</vector>
"""
    out = os.path.join(HERE, "..", "app", "src", "main", "res", "drawable",
                       "ic_launcher_foreground.xml")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w") as f:
        f.write(vec)
    print("icon.svg + ic_launcher_foreground.xml geschrieben")


if __name__ == "__main__":
    main()
