#!/usr/bin/env python3
"""Prueft, ob eine exe nur Funktionen importiert, die es unter Windows XP gibt.

    packaging/windows/check_xp_imports.py <exe> <ordner-mit-xp-dlls>

Der Ordner enthaelt die System-DLLs eines echten XP (aus C:\\WINDOWS\\system32),
mindestens die, die die exe importiert: kernel32, user32, gdi32, shell32, ole32,
ws2_32, iphlpapi, msvcrt, winmm. Wine taugt dafuer nicht, es kennt auch die
Funktionen neuerer Windows-Versionen. Braucht objdump (binutils).

Rueckgabe 0, wenn alles vorhanden ist; sonst listet das Skript, was fehlt.
Funktionen, die das Programm zur Laufzeit nachschlaegt (GetProcAddress),
erscheinen hier nicht und duerfen unter XP fehlen.
"""
import os
import re
import subprocess
import sys


def objdump(path):
    return subprocess.run(["objdump", "-p", path], check=True, capture_output=True, text=True).stdout


def imports(exe):
    found, dll = {}, None
    for line in objdump(exe).splitlines():
        m = re.match(r"\s*DLL Name: (\S+)", line)
        if m:
            dll = m.group(1).lower()
            found.setdefault(dll, set())
            continue
        m = re.match(r"\t[0-9a-f]+\s+<none>\s+[0-9a-f]+\s+(\S+)", line)
        if dll and m:
            found[dll].add(m.group(1))
    return found


def exports(dll):
    names, inside = set(), False
    for line in objdump(dll).splitlines():
        if "[Ordinal/Name Pointer] Table" in line:
            inside = True
            continue
        if inside:
            if not line.strip():
                break
            m = re.match(r"\s*\[\s*\d+\]\s+(?:\+base\[\s*\d+\]\s+[0-9a-f]+\s+)?(\S+)", line)
            if m:
                names.add(m.group(1))
    return names


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip())
        return 2
    exe, folder = sys.argv[1], sys.argv[2]
    present = {f.lower(): os.path.join(folder, f) for f in os.listdir(folder)}
    problems = 0
    for dll, funcs in sorted(imports(exe).items()):
        if dll not in present:
            print(f"{dll}: nicht im Ordner, ungeprueft ({len(funcs)} Funktionen)")
            problems += 1
            continue
        missing = sorted(funcs - exports(present[dll]))
        for name in missing:
            print(f"{dll}: {name} fehlt unter XP")
        problems += len(missing)
        if not missing:
            print(f"{dll}: alle {len(funcs)} Funktionen vorhanden")
    print("XP-tauglich" if problems == 0 else f"{problems} Problem(e)")
    return 0 if problems == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
