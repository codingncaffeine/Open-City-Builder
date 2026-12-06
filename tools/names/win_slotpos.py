#!/usr/bin/env python3
# Phase 6l (s124): wire by slot position. win_tables.py aligns a Windows class table with a part of the port class on
# the method names its slots already carry and needs two of them. A table whose class is known (structure pass or
# re/names/win-table-classes.tsv) but has fewer named slots is matched here on its length: the one part of the port
# class with exactly as many slots, where every named slot agrees by position. An open function that sits in that
# table only takes the port method at its position, when the port defines it in that class, the name is no overload
# and no Windows function has it yet.
#   python3 -I tools/names/win_slotpos.py [--holdout]    writes answers (tool win_slotpos.py), then win_ledger.py
# --holdout: over tables with named slots, how often the method at the same position of the equal-length part is the
# named one (the rule's precision; printed, nothing written).
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W          # noqa: E402
import win_owner as O       # noqa: E402
import win_tables as T      # noqa: E402
import port_vtables as PV   # noqa: E402

TOOL = 'win_slotpos.py'
tables, slots, named = W.tables(), W.slots(), W.names()
led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
ports = T.port_tables()
classes = O.table_classes()[0]

def meth(a):
    n = W.plain(named[a]) if a in named else ''
    m = n.rsplit('::', 1)[-1].split('(')[0] if '::' in n else ''
    return '~' if m.startswith('~') else m

def part_for(t, hide=None):
    cls = classes.get(t)
    cls = PV.strip_ns(cls.split(' ')[0]) if cls else ''
    if not cls or cls not in ports:
        return None
    sl = tables[t]
    fit = []
    for k, part in ports[cls].items():
        if len(part) != len(sl):
            continue
        agree = clash = 0
        for i, a in enumerate(sl):
            m = meth(a) if a != hide else ''
            if m and len({x for _, x in slots[a]}) <= 1:
                pm = '~' if part[i][0].startswith('~') else part[i][0]
                agree += m == pm
                clash += m != pm
        if not clash:
            fit.append((agree, k, part))
    if len(fit) != 1:
        return None
    return cls, fit[0][2]

if '--holdout' in sys.argv:
    ok = bad = 0
    for t, sl in tables.items():
        for i, a in enumerate(sl):
            m = meth(a)
            if not m or len(slots[a]) != 1:
                continue
            r = part_for(t, hide=a)
            if r:
                pm = '~' if r[1][i][0].startswith('~') else r[1][i][0]
                ok += pm == m
                bad += pm != m
    print('hold-out: %d named slots placed by position, %d right, %d wrong' % (ok + bad, ok, bad))
    sys.exit(0)

defs = collections.defaultdict(list)
for f, line, name, win in W.port_defs():
    defs[PV.strip_ns(name)].append((f, line, name, win))
taken = {c[5].split(' ', 1)[0] for c in led.values() if c[5] and c[7] != TOOL}
out, seen = [], set()
for t, sl in tables.items():
    r = part_for(t)
    if not r:
        continue
    cls, part = r
    for i, a in enumerate(sl):
        c = led.get(a)
        if not c or (c[4] != 'open' and c[7] != TOOL) or len(slots[a]) != 1 or a in seen:
            continue
        m, owner = part[i][0], part[i][1]
        if m.startswith('~') or owner != cls:
            continue
        d = defs.get('%s::%s' % (cls, m), [])
        if len(d) != 1 or d[0][3] or '%s:%d' % (d[0][0], d[0][1]) in taken:
            continue
        seen.add(a)
        out.append(dict(address=a, answer='wired', port='%s:%d %s' % (d[0][0], d[0][1], d[0][2]),
                        evidence='slot %d of table %s (class %s): the port class part with the same %d slots has %s at that position' % (i, t, cls, len(sl), m)))
W.write_answers(TOOL, out)
print('%d answers' % len(out))
