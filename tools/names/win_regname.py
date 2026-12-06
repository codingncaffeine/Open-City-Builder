#!/usr/bin/env python3
# Phase 6l: open functions the executable registers under a name. Script functions, commands and callbacks are handed to
# their registrar as `push function; push "name"` (or the reverse), so the name string's address sits a few bytes from
# the function's address in the code. Lists every open function with such a string within 12 bytes of a reference to it:
#   python3 -I tools/names/win_regname.py [BYTES=12]      -> re/names/win-regname.tsv (address, bytes, owner, names)
# The names are evidence for a hand row (re/names/win-hand.tsv), not answers: read where the port registers the name.
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

d = open(W.EXE, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
count = struct.unpack_from('<H', d, pe + 6)[0]
opt = struct.unpack_from('<H', d, pe + 20)[0]
base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
secs = []
for i in range(count):
    o = pe + 24 + opt + 40 * i
    vs, va, rs, ro = struct.unpack_from('<IIII', d, o + 8)
    secs.append((base + va, max(vs, rs), ro))


def off(va):
    for a, size, ro in secs:
        if a <= va < a + size:
            return ro + va - a
    return None


def cstr(va):
    o = off(va)
    if o is None or o >= len(d):
        return None
    s = d[o:d.find(b'\0', o)]
    if not 3 <= len(s) < 64 or not all(32 <= c < 127 for c in s):
        return None
    if o and 32 <= d[o - 1] < 127:
        return None                     # the middle of a longer string
    return s.decode('latin1')


def main():
    span = int(sys.argv[1]) if len(sys.argv) > 1 else 12
    lo, hi = min(a for a, _, _ in secs), max(a + s for a, s, _ in secs)
    rows = []
    for c in W.rows(W.LEDGER):
        if len(c) < 5 or c[4] != 'open':
            continue
        pat = struct.pack('<I', int(c[0], 16))
        names = []
        i = d.find(pat)
        while i != -1:
            for k in range(-span, span + 1):
                if k == 0 or not 0 <= i + k <= len(d) - 4:
                    continue
                v = struct.unpack_from('<I', d, i + k)[0]
                if lo <= v < hi:
                    s = cstr(v)
                    if s and s not in names:
                        names.append(s)
            i = d.find(pat, i + 1)
        if names:
            rows.append((c[0], c[1], c[2], ' | '.join(names[:6])))
    with open(os.path.join(W.N, 'win-regname.tsv'), 'w', encoding='utf-8') as f:
        f.write('address\tbytes\towner\tnames near a reference\n')
        for r in rows:
            f.write('\t'.join(r) + '\n')
    print('%d open functions with a name string beside a reference -> re/names/win-regname.tsv' % len(rows))


if __name__ == '__main__':
    main()
