#!/usr/bin/env python3
"""tools/names/frontier_sites.py [WIN...]: where each open phase 18 frontier row's GOG caller reaches its callee.

For every open row (or the WIN addresses given) it prints:
  - the callee's vtable slots (every GOG vtable holding the callee's address, with the slot offset),
  - each call site in the GOG caller: direct `call 0xWIN`, or an indirect `call [reg+OFF]` whose OFF is one of the
    callee's slot offsets (a candidate; the object is not tracked), with the instructions before it (the conditions)
    and a few after,
  - the port caller's definition line (open it there).
Reads re/names/port-frontier.tsv, re/names/frontier-answers.tsv, re/names/vtables.tsv, re/names/shape-win.tsv (function
starts, for the caller's extent), the GOG exe (vtable contents) and scratch/s163/gog.asm (objdump -M intel of the exe).
"""
import bisect, re, struct, sys
from pathlib import Path

R = Path(__file__).resolve().parents[2]
EXE = R / "scratch/testbed/game/Apps/SimCity 4.exe"
ASM = R / "scratch/s163/gog.asm"
BEFORE, AFTER = 14, 4

def pe_reader(path):
    d = path.read_bytes()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt = struct.unpack_from('<H', d, pe + 20)[0]
    base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
    secs = []
    for i in range(n):
        o = pe + 24 + opt + i * 40
        name = d[o:o + 8].rstrip(b'\0')
        vs, va, rs, raw = struct.unpack_from('<IIII', d, o + 8)
        flags = struct.unpack_from('<I', d, o + 36)[0]
        secs.append((base + va, max(vs, rs), raw, bool(flags & 0x20000000)))
    def rd(a):
        for va, size, raw, _ in secs:
            if va <= a < va + size and raw + a - va + 4 <= len(d):
                return struct.unpack_from('<I', d, raw + a - va)[0]
        return None
    code = [(va, va + size) for va, size, _, x in secs if x]
    return rd, code

def main():
    rd, code = pe_reader(EXE)
    is_code = lambda v: v is not None and any(lo <= v < hi for lo, hi in code)
    starts = sorted(int(l.split('\t')[0], 16) for l in (R / "re/names/shape-win.tsv").read_text().splitlines()[1:] if l)
    vt_names = {}
    for l in (R / "re/names/vtables.tsv").read_text().splitlines():
        f = l.split('\t')
        if len(f) > 1: vt_names[int(f[0], 16)] = f[1]
    # vtable contents: consecutive code pointers from each listed vtable start (to the next listed start, max 600 slots)
    vt_starts = sorted(vt_names)
    slots = {}   # callee -> [(vtable, class, offset)]
    for i, vt in enumerate(vt_starts):
        end = vt_starts[i + 1] if i + 1 < len(vt_starts) else vt + 600 * 4
        for off in range(0, min(end - vt, 600 * 4), 4):
            v = rd(vt + off)
            if not is_code(v): break
            slots.setdefault(v, []).append((vt, vt_names[vt], off))
    globals_ = {}
    for l in (R / "re/names/globals.tsv").read_text().splitlines():
        g = l.split('\t')
        if len(g) > 1: globals_[int(g[0], 16)] = g[1]
    def this_source(i):
        # the nearest load of ecx before the call: a global (named from globals.tsv), a member, or a stack slot
        for j in range(i - 1, max(i0 - 1, i - 30), -1):
            m = re.search(r'mov\s+ecx,(.*)$', lines[j])
            if not m: continue
            src = m.group(1).strip()
            g = re.search(r'ds:0x([0-9a-f]+)', src)
            if g: return f"this = {globals_.get(int(g.group(1), 16), 'global ' + g.group(1))}"
            return f"this = {src}"
        return "this = ?"
    edges = {}   # (caller, callee) -> call addresses the GOG coverage run saw (virtual and folded calls included)
    for l in (R / "re/names/run-edges-win.tsv").read_text().splitlines():
        e = l.split('\t')
        if len(e) == 3 and e[1] != "site": edges.setdefault((e[0], e[2]), []).append(int(e[1], 16))
    answered = {l.split('\t')[0] for l in (R / "re/names/frontier-answers.tsv").read_text().splitlines()[1:] if l}
    rows = []
    for l in (R / "re/names/port-frontier.tsv").read_text().splitlines()[1:]:
        f = l.split('\t')
        if len(f) < 9: continue
        rows.append(f)
    # CALLEE@CALLER (GOG addresses) checks a pair that is not a frontier row (a deeper row whose caller the port runs)
    pairs = [w.lower().split('@') for w in sys.argv[1:] if '@' in w]
    want = [w.lower().zfill(8) for w in sys.argv[1:] if '@' not in w]
    rows = [f for f in rows if (f[4] in want) if want] if want else ([] if pairs else [f for f in rows if f[4] not in answered])
    fnames = {}
    for l in (R / "re/names/functions.tsv").read_text(errors='replace').splitlines():
        g = l.split('\t')
        if len(g) > 1: fnames[g[0].zfill(8)] = g[1].split('(')[0]
    for callee, caller in pairs:
        callee, caller = callee.zfill(8), caller.zfill(8)
        rows.append(['?', caller, '', fnames.get(callee, callee), callee, '', '', '', ''])
    lines = ASM.read_text(errors='replace').splitlines()
    addr_of = []
    for i, t in enumerate(lines):
        m = re.match(r'\s+([0-9a-f]+):', t)
        addr_of.append(int(m.group(1), 16) if m else -1)
    index = {a: i for i, a in enumerate(addr_of) if a >= 0}
    for f in rows:
        port_caller, caller, _, callee_name, win, stage, callee_def, caller_def, incall = f[:9]
        c, w = int(caller, 16), int(win, 16)
        k = bisect.bisect_right(starts, c)
        end = starts[k] if k < len(starts) else c + 0x4000
        offs = sorted({off for _, _, off in slots.get(w, [])})
        print(f"### {win} {callee_name}  <-  {caller} {port_caller}   [{stage}, port file: {incall}]")
        print(f"    port callee {callee_def}   port caller {caller_def}")
        vts = slots.get(w, [])
        if vts: print("    vtable slots: " + ", ".join(f"{cls}@{vt:06x}+0x{off:x}" for vt, cls, off in vts[:8]) + (" ..." if len(vts) > 8 else ""))
        i0 = index.get(c)
        if i0 is None:
            print("    (caller not in the asm)"); continue
        found = 0
        seen = edges.get((caller, win), [])
        if seen:   # the run's own edges: exact, so only these
            for site in sorted(set(seen)):
                k = index.get(site)
                if k is None: continue
                found += 1
                print(f"  -- run edge at {site:06x}  ({this_source(k)})")
                for j in range(max(i0, k - BEFORE), min(len(lines), k + AFTER + 1)): print("    " + lines[j].strip())
            print(); continue
        i = i0
        while i < len(lines) and (addr_of[i] < 0 or addr_of[i] < end):
            t = lines[i]
            hit = False
            if re.search(r'call\s+0x%x$' % w, t): hit = 'direct'
            else:
                m = re.search(r'call\s+DWORD PTR \[e[a-z]{2}\+0x([0-9a-f]+)\]', t)
                if m and int(m.group(1), 16) in offs: hit = 'slot'
            if hit:
                found += 1
                print(f"  -- {hit} call at {addr_of[i]:06x}  ({this_source(i)})")
                for j in range(max(i0, i - BEFORE), min(len(lines), i + AFTER + 1)): print("    " + lines[j].strip())
            i += 1
        if not found: print("    no call site found (an inlined call, a call through a member function pointer, or a jump table)")
        print()

if __name__ == '__main__':
    main()
