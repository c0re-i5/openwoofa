#!/usr/bin/env python3
"""Categorize WFA strings from qagame for scope analysis."""

with open("qagame_strings.txt") as f:
    strings = [l.strip() for l in f if l.strip()]

cats = {}
for s in strings:
    line = s.split(": ", 1)[1] if ": " in s else s
    if line.startswith("weapon_"):
        cats.setdefault("weapons", []).append(line)
    elif line.startswith("item_"):
        cats.setdefault("items", []).append(line)
    elif line.startswith("MOD_"):
        cats.setdefault("mods", []).append(line)
    elif line.startswith("sound/"):
        cats.setdefault("sounds", []).append(line)
    elif line.startswith("models/"):
        cats.setdefault("models", []).append(line)
    elif line.startswith("gfx/") or line.startswith("sprites/"):
        cats.setdefault("shaders", []).append(line)
    elif line.startswith("wf"):
        cats.setdefault("cvars_wf", []).append(line)

for k in sorted(cats.keys()):
    unique = sorted(set(cats[k]))
    print("--- %s (%d unique) ---" % (k, len(unique)))
    for item in unique:
        print("  " + item)
    print()
