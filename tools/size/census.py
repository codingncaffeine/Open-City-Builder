#!/usr/bin/env python3
"""The census of 256-cell assumptions (phase 14, 512x512 cities).

Lists every source line under native/src that looks like it ties a city cell coordinate to 8 bits or to a 256-cell
city: packed (x << 8) | z keys and their decoding, 256 / 0x100 bounds, 0x10000-entry tables, 8-bit cell fields.
Each hit is one row: KIND, FILE:LINE, the line. A row is answered in local-notes/SIZE-CENSUS.md by FILE:LINE-free key
(FILE + the trimmed line text) so the answers survive edits elsewhere in the file.

Usage: tools/size/census.py [--open ANSWERS.md]   (--open: only the rows with no answer yet)
"""
import os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'native', 'src')
DIRS = ['sc4', 'app', 'gz', 'render']
CELL = r'(?:\b(?:x|z|x0|z0|x1|z1|x2|z2|cx|cz|nx|nz|px|pz|tx|tz|ax|az|bx|bz|col|row|cell\w*|\w*[Cc]ell[XZ]\w*|\w*[XZ]_?|key|at\.[xz]|a\.[xz]|b\.[xz]|\w+\.[xz]|\w+->[xz])\b)'
NOT = re.compile(r'colou?r|rgb|argb|alpha|\bbyte|pixel|glyph|font|utf|unicode|crc|hash\b|checksum|version|sound|audio|volume|' 
                 r'\bshade|channel|\bfx\b|\bid\b.*<< 8|instance|<< 8 \| *b\b|>> 8\) & 0xff\)? *[,;]? *// *[gG]|0x10000\.0|65536\.0f?', re.I)
KINDS = [
    ('pack8', re.compile(CELL + r'[^;\n]{0,12}<< ?8\b|<< ?8\)? *\| *' + CELL)),
    ('unpack8', re.compile(r'>> ?8\b[^;\n]{0,20}|& ?0xff\b')),
    ('bound256', re.compile(r'[<>]=? ?(?:256u?|0x100u?|255u?|0xffu?)\b')),
    ('table64k', re.compile(r'\b(?:0x10000u?|65536u?)\b')),
    ('u8cell', re.compile(r'std::uint8_t +' + CELL + r'|uint8_t\(' + CELL + r'\)|static_cast<std::uint8_t>\( *' + CELL + r' *\)')),
    ('u16key', re.compile(r'std::uint16_t\(\(?\(?' + CELL + r'|uint16_t key\b')),
]

def hits():
    for d in DIRS:
        for base, _, files in os.walk(os.path.join(ROOT, d)):
            for f in sorted(files):
                if not f.endswith(('.cpp', '.h')): continue
                p = os.path.join(base, f)
                rel = os.path.relpath(p, ROOT)
                with open(p, encoding='utf-8', errors='replace') as fh:
                    for n, line in enumerate(fh, 1):
                        code = line.split('//')[0]
                        if not code.strip() or NOT.search(code): continue
                        for kind, rx in KINDS:
                            if not rx.search(code): continue
                            if kind in ('unpack8', 'bound256') and not re.search(CELL, code): continue
                            yield kind, rel, n, line.strip()
                            break

def answered(path):
    keys = set()
    if path and os.path.exists(path):
        for l in open(path, encoding='utf-8'):
            m = re.match(r'\| *(\S+) *\| *`(.*)` *\|', l)
            if m: keys.add((m.group(1), m.group(2)))
    return keys

def main():
    only = None
    if len(sys.argv) > 2 and sys.argv[1] == '--open': only = answered(sys.argv[2])
    rows = list(hits())
    count = {}
    for kind, rel, n, text in rows:
        if only is not None and (rel, text.replace('`', "'")) in only: continue
        count[kind] = count.get(kind, 0) + 1
        print(f'{kind}\t{rel}:{n}\t{text}')
    print('# ' + ', '.join(f'{k} {v}' for k, v in sorted(count.items())) + f', total {sum(count.values())}', file=sys.stderr)

if __name__ == '__main__': main()
