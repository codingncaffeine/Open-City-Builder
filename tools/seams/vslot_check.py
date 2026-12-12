#!/usr/bin/env python3
"""tools/seams/vslot_check.py [DIR...]: interfaces whose C++ vtable slots differ from the slots their comments claim.

For every class that derives from cIGZUnknown alone (`class X : public cIGZUnknown {`), the virtual methods declared in the
class body get the Itanium slots the port compiles (cIGZUnknown's three first; a virtual destructor takes two), and each
method whose line comment names `vslot 0xNN` (a 64-bit byte offset, slot = NN / 8) or `[N]` is checked against it. A
mismatch means a caller that reaches the object through this interface calls a different method than the comment says,
which is what happens when a class is a "view" of another vtable (s164: the catalog view's ICatalogScrollTarget called the
menu frame's AsIGZWin). Overloads, conditional compilation and macros are not followed; read each hit.
"""
import re, sys
from pathlib import Path

def rel(f):
    try: return f.relative_to(R)
    except ValueError: return f

R = Path(__file__).resolve().parents[2]
dirs = [Path(d) for d in sys.argv[1:] if not d.startswith('-')] or [R / "native/src"]
CLASS = re.compile(r'^\s*class\s+(\w+)\s*(?:final\s*)?:\s*public\s+cIGZUnknown\s*\{')
VIRT = re.compile(r'^\s*virtual\s+(.*?)\)\s*(?:const\s*)?(?:=\s*0|override|\{|;)')
VSLOT = re.compile(r'vslot\s+0x([0-9a-f]+)', re.I)
INDEX = re.compile(r'//.*?\[(\d+)\]')
hits = 0
flagged = {}
for d in dirs:
    for f in sorted(d.rglob('*.h')):
        lines = f.read_text(errors='replace').splitlines()
        i = 0
        while i < len(lines):
            m = CLASS.match(lines[i])
            if not m:
                i += 1; continue
            name, depth, slot, j = m.group(1), lines[i].count('{') - lines[i].count('}'), 3, i + 1
            while j < len(lines) and depth > 0:
                t = lines[j]
                code = t.split('//')[0]
                if depth == 1 and code.strip().startswith('virtual'):
                    is_dtor = '~' in code
                    comment = t[len(code):]
                    claimed = None
                    v = VSLOT.search(comment)
                    if v: claimed = int(v.group(1), 16) // 8
                    else:
                        x = INDEX.search(t)
                        if x: claimed = int(x.group(1))
                    if claimed is not None and claimed != slot and not is_dtor:
                        hits += 1
                        flagged.setdefault(name, []).append(f"{rel(f)}:{j + 1}")
                        if '-v' in sys.argv: print(f"{rel(f)}:{j + 1}: {name}: compiled slot {slot}, comment says {claimed}: {code.strip()[:90]}")
                    slot += 2 if is_dtor else 1
                depth += code.count('{') - code.count('}')
                j += 1
            i = j
# Pass 2: the precise danger: an interface no class in the tree derives from (so no object really has its vtable) that a
# QueryInterface result is cast to: every call through it lands on whatever the real object has in that slot.
allnames = set()
texts = {}
for d in dirs:
    for f in sorted(list(d.rglob('*.cpp')) + list(d.rglob('*.h'))):
        texts[f] = f.read_text(errors='replace')
        for m in re.finditer(r'class\s+(\w+)\s*(?:final\s*)?:\s*public\s+cIGZUnknown\s*\{', texts[f]): allnames.add(m.group(1))
derived = {n: 0 for n in allnames}
for f, t in texts.items():
    for m in re.finditer(r'(?:class|struct)\s+\w+(?:\s+final)?\s*:\s*([^{;]*)\{', t):
        for base in re.findall(r'(?:public|private|protected)?\s*(?:virtual\s+)?(?:\w+::)*(\w+)', m.group(1)):
            if base in derived: derived[base] += 1
risky = 0
for f, t in texts.items():
    lines = t.splitlines()
    for k, line in enumerate(lines):
        for name in re.findall(r'(?:static|reinterpret)_cast<\s*(?:const\s+)?(\w+)\s*\*\s*>', line):
            if derived.get(name, 1) != 0: continue
            if 'QueryInterface' in ' '.join(lines[max(0, k - 4):k + 1]):
                risky += 1
                print(f"RISKY {rel(f)}:{k + 1}: a QueryInterface result cast to {name}, which no class derives from")
print(f"{hits} slot comments differ from the compiled slots ({len(flagged)} interfaces, -v lists them); {risky} risky casts", file=sys.stderr)
