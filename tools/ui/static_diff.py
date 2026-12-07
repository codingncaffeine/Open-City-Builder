#!/usr/bin/env python3
# Phase 6n step 2: which input control IDs (re/ui/controls.tsv) the GOG Windows build's code tests and whether the port's
# code has them. A control ID is looked for as a constant in every decompiled Windows function and in native/src (hex or
# decimal literal). Classes:
#   win+port   both have it (the port handles it, or at least names it)
#   win-only   a Windows function uses the ID and the port never names it: a control that may do nothing in the port
#   neither    no code names it (a container, a control the game reads only by its parent, or a generic button)
# Output re/ui/static-diff.tsv: id, class, Windows functions (address + name, at most 6), port files (at most 6), the
# scripts and captions that carry the ID.
#   python3 -I tools/ui/static_diff.py
import collections
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
FUN = os.path.join(ROOT, 'scratch/downloads/sc4-research-win/artifacts/code/SimCity4-deep/functions')
SRC = os.path.join(ROOT, 'native/src')
HEX = re.compile(r'0x([0-9a-fA-F]{1,8})[uUlL]*\b')
SMALL = 0x100   # IDs below this are too common as constants to mean anything

names = {}
for line in open(os.path.join(ROOT, 're/names/functions.tsv'), encoding='utf-8', errors='replace'):
    p = line.rstrip('\n').split('\t')
    if len(p) > 1:
        names[p[0].lower().zfill(8)] = p[1]

controls = collections.defaultdict(list)
for line in open(os.path.join(ROOT, 're/ui/controls.tsv'), encoding='utf-8'):
    c = line.rstrip('\n').split('\t')
    if c[0] == 'group' or c[5] != 'input' or not c[2].startswith('0x'):
        continue
    controls[int(c[2], 16)].append(c)
wanted = {i for i in controls if i >= SMALL}

win = collections.defaultdict(set)
for fn in os.listdir(FUN):
    if not fn.endswith('.c'):
        continue
    text = open(os.path.join(FUN, fn), encoding='utf-8', errors='replace').read()
    for h in HEX.findall(text):
        v = int(h, 16)
        if v in wanted:
            win[v].add(fn[:-2])
    # Ghidra writes some constants as negative decimals or plain decimals
    for d in re.findall(r'(?<![\w.])(-?\d{4,10})(?![\w.])', text):
        v = int(d) & 0xffffffff
        if v in wanted:
            win[v].add(fn[:-2])

port = collections.defaultdict(set)
for dirpath, _, files in os.walk(SRC):
    for fn in files:
        if not fn.endswith(('.cpp', '.h', '.mm', '.inc')):
            continue
        path = os.path.join(dirpath, fn)
        text = open(path, encoding='utf-8', errors='replace').read()
        for h in HEX.findall(text):
            v = int(h, 16)
            if v in wanted:
                port[v].add(os.path.relpath(path, ROOT))

out = os.path.join(ROOT, 're/ui/static-diff.tsv')
counts = collections.Counter()
with open(out, 'w', encoding='utf-8') as f:
    f.write('id\tclass\twindows\tport\tscripts\ttext\n')
    for i in sorted(wanted):
        cls = 'win+port' if win[i] and port[i] else 'win-only' if win[i] else 'port-only' if port[i] else 'neither'
        counts[cls] += 1
        w = ' '.join('%s:%s' % (a, names.get(a, '?')) for a in sorted(win[i])[:6])
        p = ' '.join(sorted(port[i])[:6])
        rows = controls[i]
        scripts = ' '.join(sorted({r[1] for r in rows})[:6])
        text = ' | '.join(sorted({r[6] for r in rows if r[6]})[:3])
        f.write('0x%08x\t%s\t%s\t%s\t%s\t%s\n' % (i, cls, w, p, scripts, text))
print(dict(counts), '->', out)
