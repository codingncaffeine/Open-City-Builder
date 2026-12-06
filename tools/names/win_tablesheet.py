#!/usr/bin/env python3
# Phase 6l (s124): table sheets. One Windows class table whose class is known, slot by slot, beside the port class's
# own slot order (clang's layout, re/names/port-vtables.tsv). The two orders differ where the compilers differ
# (overloads, destructors, interfaces merged in the port), so the open slots are placed by reading: the named slots
# are the anchors, the bodies decide the rest.
#   python3 -I tools/names/win_tablesheet.py TABLE     writes re/names/tablesheet/sheet.md
#   python3 -I tools/names/win_tablesheet.py --list    tables of a known class with open slots, most open first
#   python3 -I tools/names/win_tablesheet.py --take    verdicts as win_reached.py takes them (re/names/tablesheet/verdicts.tsv)
# A few named slots are shown without their name as known rows.
import collections, io, contextlib, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W          # noqa: E402
import packet               # noqa: E402
import win_confirm as C     # noqa: E402
import win_reached as R     # noqa: E402
with contextlib.redirect_stdout(io.StringIO()):
    sys.argv, _argv = sys.argv[:1], sys.argv
    import win_slotpos as S     # noqa: E402
    sys.argv = _argv

DIR = os.path.join(W.N, 'tablesheet')
HEAD = int(os.environ.get('TABLE_LINES', '9'))
led = C.ledger()

def open_slots(t):
    return [a for a in dict.fromkeys(S.tables[t]) if led.get(a, [''] * 5)[4] == 'open']

def listing():
    rows = []
    for t in S.tables:
        cls = S.classes.get(t)
        if cls and open_slots(t):
            c = S.PV.strip_ns(cls.split(' ')[0])
            rows.append((len(open_slots(t)), t, c, len(S.tables[t]), sorted(len(p) for p in S.ports.get(c, {}).values())))
    for r in sorted(rows, reverse=True)[:int(os.environ.get('TABLE_LIST', '40'))]:
        print('%3d open  %s  %s  %d slots, port parts %s' % r)

def sheet(t):
    cls = S.PV.strip_ns(S.classes[t].split(' ')[0])
    sl = S.tables[t]
    parts = S.ports.get(cls, {})
    if not parts:
        sys.exit('the port layouts have no class %s' % cls)
    k = min(parts, key=lambda k: abs(len(parts[k]) - len(sl)))
    part = parts[k]
    defs = collections.defaultdict(list)
    for f, line, name, win in W.port_defs():
        defs[S.PV.strip_ns(name)].append(('%s:%d %s' % (f, line, name), win))
    w = packet.World()
    out = ['# Table sheet: Windows table %s, class %s, %d slots; port part %d has %d' % (t, cls, len(sl), k, len(part)), '',
           '## Port slot order (index method [defining class] where defined; * = already paired)', '']
    for i, (m, owner, sig, *_r) in enumerate(part):
        d = defs.get('%s::%s' % (owner, m), [])
        out.append('p%-3d %s %s%s  %s' % (i, m, sig[:50], '' if owner == cls else ' [%s]' % owner,
                                          ' | '.join('%s%s' % (x.replace('native/src/', '').rsplit(' ', 1)[0], '*' if wn else '') for x, wn in d[:3])))
    rnd = random.Random(len(sl) * 7919)
    port_of = {a: c[5] for a, c in led.items() if c[4] == 'wired' and c[5]}
    for f, line, name, win in W.port_defs():
        if win:
            port_of.setdefault(W.a8(win), '%s:%d %s' % (f, line, name))
    cand = [a for a in dict.fromkeys(sl) if a in port_of and len(S.slots[a]) == 1]
    hidden = set(rnd.sample(cand, min(len(cand), 3)))
    out += ['', '## Windows slots in order', '']
    key, n = [], 0
    pops = W.pops()
    for i, a in enumerate(sl):
        c = led.get(a)
        if a in sl[:i]:
            out.append('s%-3d same function as slot %d' % (i, sl.index(a)))
            continue
        if (c and c[4] == 'open') or a in hidden:
            n += 1
            rid = 'R%02d' % n
            key.append('%s\t%s\t\t%s' % (rid, a, port_of[a] if a in hidden else ''))
            out.append('s%-3d ### %s  (%s bytes%s%s)' % (i, rid, w.sizes.get(a, '?'), ', pops %d' % pops[a] if a in pops else '',
                                                        ', also in %d other tables' % (len(S.slots[a]) - 1) if len(S.slots[a]) > 1 else ''))
            text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
            out.extend('     ' + l for l in C.cap(text, max(HEAD, 6))[1:])
        else:
            out.append('s%-3d %s' % (i, w.label(a, {}) if not (c and c[5]) else c[5].split(' ', 1)[-1] + ' (' + c[4] + ')' if c else w.label(a, {})))
    os.makedirs(DIR, exist_ok=True)
    open(os.path.join(DIR, 'sheet.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'sheet.key'), 'w').write('\n'.join(key) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    print('table %s (%s): %d rows (%d known) in re/names/tablesheet/sheet.md' % (t, cls, n, len(hidden)))

if '--list' in sys.argv:
    listing()
elif '--take' in sys.argv:
    R.DIR = DIR
    R.SEEN = os.path.join(W.N, 'tablesheet-seen.tsv')
    R.take()
elif len(sys.argv) > 1:
    sheet(W.a8(sys.argv[1]))
else:
    sys.exit('see the header')
