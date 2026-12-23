#!/usr/bin/env python3
"""Write the list of names of a Glide DLL from the functions in pe/glide.
Usage: tools/glide_exports.py 2 > pe/glide/glide2x.def, the same with 3, and with 1 for glide.def"""
from pathlib import Path
import re
import sys

version = sys.argv[1]
folder = Path(__file__).resolve().parents[1] / "pe/glide"
text = "".join((folder / name).read_text() for name in ("shared.inc", *(f"exports{n}.inc" for n in ("21" if version == "1" else version))))
print(f"LIBRARY {"glide" if version == "1" else f"glide{version}x"}\n; Written by tools/glide_exports.py. Programs look for a leading underscore and the size of the arguments.\nEXPORTS")
for name, args in sorted(re.findall(r"^API\([^)]*\) (\w+)\((.*?)\) \{", text, re.M | re.S)):
    size = 4 * (args.count(",") + 1) if args.strip() else 0
    print(f'    "_{name}@{size}"={name}@{size}')
