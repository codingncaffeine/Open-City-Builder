#!/usr/bin/env python3
# tools/seams/vt.py CLASS [OFFSET...]: the GOG Windows build's vtables of CLASS (re/names/vtables.tsv), each slot's offset,
# address and name (re/names/functions.tsv); with OFFSETs (hex), only those slots. For mapping a port "vslot" comment to the
# Windows function. Needs the exe at scratch/testbed/game/Apps/SimCity 4.exe (not in the repository).
import os, struct, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
exe = open(os.path.join(root, "scratch/testbed/game/Apps/SimCity 4.exe"), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3c)[0]; n = struct.unpack_from("<H", exe, pe + 6)[0]; opt = struct.unpack_from("<H", exe, pe + 20)[0]
base = struct.unpack_from("<I", exe, pe + 24 + 28)[0]
secs = [struct.unpack_from("<IIII", exe, pe + 24 + opt + 40 * k + 8) for k in range(n)]
def dword(a):
    r = a - base
    for vs, va, rs, ra in secs:
        if va <= r < va + rs: return struct.unpack_from("<I", exe, ra + r - va)[0]
    return None
names = {}
for line in open(os.path.join(root, "re/names/functions.tsv")):
    p = line.split("\t")
    if len(p) > 1: names[int(p[0], 16)] = p[1]
cls, wanted = sys.argv[1], [int(x, 16) for x in sys.argv[2:]]
for line in open(os.path.join(root, "re/names/vtables.tsv")):
    p = line.rstrip("\n").split("\t")
    if len(p) < 2 or p[1] != cls: continue
    vt = int(p[0], 16); print(f"== {cls} vtable {vt:#x} (view {p[2]})")
    for off in (wanted or range(0, 0x400, 4)):
        a = dword(vt + off)
        if a is None or not (base <= a < base + 0x800000):
            if not wanted: break
            continue
        print(f"  {off:#05x} {a:#08x} {names.get(a, '')[:110]}")
