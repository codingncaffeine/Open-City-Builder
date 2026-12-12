#!/usr/bin/env python3
"""tools/names/row_brief.py [--deeper] [--frontier] [WIN...]: one short brief per open phase 18 row, to answer it without reading
whole functions.

For each row (the WIN addresses given, else every open deeper row with --deeper and/or every open frontier row with --frontier):
  - the callee's name and the port's definition line,
  - each GOG caller that reached it at run time (re/names/run-edges-win.tsv): its name, whether the port ran a function of
    that name, the decompile lines around the call (FUN_<callee> or, for virtual calls, the lines around the call site's
    decompiled neighborhood are not tracked: then the asm site +-6 instructions from scratch/s163/gog.asm),
  - the port caller's lines naming the callee's method (grep inside the port function's body).
Decompiles are cached in re/names/dec-cache/ADDR.c; the missing ones are made in ONE Ghidra run (scratch/s160/dec.sh), so
a batch of rows costs one ~5 minute run. --no-dec uses the cache only.
"""
import collections, re, subprocess, sys
from pathlib import Path

R = Path(__file__).resolve().parents[2]
N = R / "re/names"
CACHE = N / "dec-cache"
ASM = R / "scratch/s163/gog.asm"
SRC = R / "native/src"
CONTEXT = 3

def tsv(path):
    return [l.split('\t') for l in path.read_text(errors='replace').splitlines() if l]

names = {f[0].zfill(8): re.sub(r'\(.*', '', f[1]) for f in tsv(N / "functions.tsv") if len(f) > 1}
ran = set((N / "port-ran-names.txt").read_text().split('\n'))
ledger = {f[0]: f for f in tsv(N / "win-ledger.tsv")[1:] if len(f) > 5}
edges = collections.defaultdict(list)   # callee -> [(caller, site)]
for f in tsv(N / "run-edges-win.tsv"):
    if len(f) == 3 and f[1] != 'site': edges[f[2]].append((f[0], f[1]))
answered = {f[0] for f in tsv(N / "frontier-answers.tsv")[1:]}

args = [a for a in sys.argv[1:] if not a.startswith('--')]
flags = {a for a in sys.argv[1:] if a.startswith('--')}
rows = list(args)
if not rows:
    if '--deeper' in flags:
        rows += [f[0] for f in tsv(N / "port-deeper.tsv")[1:] if len(f) >= 4 and f[3] == '-' and f[0] not in answered]
    if '--frontier' in flags:
        rows += [f[4] for f in tsv(N / "port-frontier.tsv")[1:] if len(f) > 4 and f[4] not in answered]
rows = list(dict.fromkeys(rows))

CACHE.mkdir(exist_ok=True)
want = sorted({c for w in rows for c, _ in edges.get(w, [])} - {p.stem for p in CACHE.glob('*.c')})
if want and '--no-dec' not in flags:
    print(f"decompiling {len(want)} GOG callers in one run ...", file=sys.stderr)
    out = subprocess.run(['taskset', '-c', '16-23', 'nice', '-n', '10', 'bash', str(R / 'scratch/s160/dec.sh'), *want],
                         capture_output=True, text=True).stdout
    for block in re.split(r'^(?==== )', out, flags=re.M):
        m = re.match(r'=== \S+ \S+ \(asked ([0-9a-f]+)\)', block)
        if m: (CACHE / f"{m.group(1)}.c").write_text(block)

asm_lines = None
def asm_site(site, before=6, after=2):
    global asm_lines
    if asm_lines is None: asm_lines = ASM.read_text(errors='replace').splitlines()
    key = f"  {int(site, 16):x}:"
    for i, l in enumerate(asm_lines):
        if l.startswith(key):
            return [x[:100] for x in asm_lines[max(0, i - before):i + after + 1]]
    return []

def port_def(name):
    if '::' not in name: return None
    out = subprocess.run(['grep', '-rnE', '--include=*.cpp', '--include=*.h', re.escape(name) + r'\(', str(SRC)],
                         capture_output=True, text=True).stdout.splitlines()
    for l in out:   # prefer a definition (no trailing ';')
        if not l.rstrip().endswith(';'): return l.split(':', 2)[:2]
    return out[0].split(':', 2)[:2] if out else None

def body_lines(path, line, word, limit=6):
    text = Path(path).read_text(errors='replace').splitlines()
    i, depth, seen, hits = int(line) - 1, 0, False, []
    while i < len(text) and i < int(line) + 600:
        depth += text[i].count('{') - text[i].count('}')
        if '{' in text[i]: seen = True
        if word in text[i] and i != int(line) - 1: hits.append(f"{i + 1}: {text[i].strip()[:150]}")
        if seen and depth <= 0: break
        i += 1
    return hits[:limit]

for w in rows:
    callee = names.get(w, (ledger.get(w) or ['', '', '?'])[2] or '?')
    method = callee.split('::')[-1]
    d = port_def(callee)
    print(f"#### {w} {callee}   port: {(d[0].replace(str(SRC) + '/', '') + ':' + d[1]) if d else 'NOT IN PORT'}")
    for caller, site in edges.get(w, [])[:4]:
        cn = names.get(caller)
        label = cn
        if not cn and caller in ledger:
            lf = ledger[caller]
            cn = lf[5].split(' ')[-1] if lf[5] else ''
            label = f"[{lf[2]}] ledger {lf[4]} -> {lf[5] or '-'}"
        cn = cn or '?'
        print(f"  <- {caller} {label}  [{'port ran' if cn in ran else 'port NOT run' if '::' in cn else '-'}]")
        site_asm = asm_site(site)
        slot = None
        for x in reversed(site_asm[:7]):
            m = re.search(r'call\s+DWORD PTR \[\w+\+(0x[0-9a-f]+)\]', x)
            if m: slot = m.group(1); break
        c = CACHE / f"{caller}.c"
        shown = False
        if c.exists():
            lines = c.read_text().splitlines()
            for i, l in enumerate(lines):
                if f"FUN_{w}" in l or (method and len(method) > 3 and method in l) or (slot and f"+ {slot}))" in l):
                    for x in lines[max(0, i - CONTEXT):i + CONTEXT + 1]: print("     | " + x.rstrip()[:140])
                    print("     | ...")
                    shown = True
        if not shown:
            for x in site_asm: print("     a " + x)
        pd = port_def(cn) if '::' in cn else None
        if pd:
            hits = body_lines(pd[0], pd[1], method)
            print(f"     port {pd[0].replace(str(SRC) + '/', '')}:{pd[1]}: " + ("; ".join(hits) if hits else f"(no line names {method})"))
