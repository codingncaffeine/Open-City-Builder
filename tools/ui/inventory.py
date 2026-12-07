#!/usr/bin/env python3
# Phase 6n step 1: every window of the game's UI scripts (SimCity_1.dat, type 0, groups 0x96a006b0 and 0x08000600), one
# row per window: script instance, control ID, class, button style, caption / tip text, parent IDs (outermost first).
# Input controls are every class but text, bitmaps, rectangles and plain containers, and buttons of style "label".
#   python3 -I tools/ui/inventory.py [OUT, default re/ui/controls.tsv]
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'identity'))
import savediff  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
DAT = os.path.join(ROOT, 'scratch', 'testbed', 'game', 'SimCity_1.dat')
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 're', 'ui', 'controls.tsv')
GROUPS = (0x96a006b0, 0x08000600)
# display-only classes: text, bitmaps, rectangles, plain containers, the drive dashboard's dials (0xcbcbf1e0), the game's
# text window (0xaa7cecfd) and the city toolbar's gauges (0xc7a0e17e RCI bar, 0xaa5c2f86 trend bar)
PASSIVE = {'GZWinText', 'GZWinBMP', 'GZWinFlatRect', 'GZWinGen', '0x89e1567c', '0xcbcbf1e0', '0xaa7cecfd', '0xc7a0e17e',
           '0xaa5c2f86'}
TAG = re.compile(rb'<\s*(/?)\s*(LEGACY|CHILDREN)([^>]*)>', re.I)
ATTR = re.compile(r'(\w+)=("[^"]*"|\([^)]*\)|\{[^}]*\}|\S+)')


def attrs(text):
    return {k.lower(): v.strip('"') for k, v in ATTR.findall(text)}


def main():
    recs = savediff.load(DAT)
    rows = []
    for (t, g, i), data in sorted(recs.items()):
        if t != 0 or g not in GROUPS or b'<LEGACY' not in data[:4000]:
            continue
        stack, last = [], None
        for m in TAG.finditer(data):
            close, kind, body = m.group(1), m.group(2).decode().upper(), m.group(3).decode("latin-1")
            if kind == 'CHILDREN':
                if close:
                    stack.pop() if stack else None
                else:
                    stack.append(last)
                continue
            if close:
                continue
            a = attrs(body)
            cls, wid = a.get('clsid', '?'), a.get('id', '?').lower()
            style = a.get('style', '')
            text = a.get('caption', '') or a.get('tiptext', '') or a.get('tipstext', '')
            active = cls not in PASSIVE and not (cls == 'GZWinBtn' and style == 'label')
            rows.append(('%08x' % g, '%08x' % i, wid, cls, style, 'input' if active else 'passive',
                         re.sub(r'\s+', ' ', text)[:80], '/'.join(x for x in stack if x)))
            last = wid
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        f.write('group\tscript\tid\tclass\tstyle\tkind\ttext\tparents\n')
        for r in rows:
            f.write('\t'.join(r) + '\n')
    inputs = [r for r in rows if r[5] == 'input']
    print('%d windows in %d scripts, %d input controls (%d distinct IDs) -> %s' % (
        len(rows), len({(r[0], r[1]) for r in rows}), len(inputs), len({r[2] for r in inputs}), OUT))


main()
