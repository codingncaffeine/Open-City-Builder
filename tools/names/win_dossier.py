#!/usr/bin/env python3
# Phase 6l (s124; USER: "name the class"): a dossier per unnamed class table of the Windows exe (the exe has no run-time
# type names beyond its exception types), so the class can be named from the Windows game itself:
#   - the tables its constructors store together (a named sibling or base names the family)
#   - who constructs it (the named callers of the functions that store the table)
#   - the ids its constructor and QueryInterface hold (service id, interface ids, message ids), each looked up in the
#     port sources, where the same ids carry names
#   - the strings its slot functions use
#   python3 -I tools/names/win_dossier.py [N]        the N unnamed tables with most open rows (default 12)
#   python3 -I tools/names/win_dossier.py TABLE...   the tables given (addresses)
import collections, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
tabs, names, strs = W.tables(), W.names(), W.strings()
callers, callees = W.calls()
stores = collections.defaultdict(set)
for fn, ts in W.writers().items():
    for t in ts:
        stores[t].add(fn)
tab_of_fn = W.writers()

def label(a):
    if a in names:
        return W.plain(names[a])[:60]
    c = led.get(a)
    if c and c[5]:
        return c[5].split(' ', 1)[-1][:60]
    return '%s_%s' % (c[4] if c else 'fn', a)

def table_label(t):
    named = [W.plain(names[x]) for x in tabs.get(t, ()) if x in names and '::' in names[x]]
    cls = collections.Counter(n.rsplit('::', 1)[0] for n in named).most_common(2)
    return '%s%s' % (t, ' (' + ', '.join(k for k, _ in cls) + ')' if cls else '')

def ids(a):
    out = []
    for m in re.finditer(r'(-?)0x([0-9a-f]{7,8})\b', W.decompile(a)):
        v = int(m.group(2), 16)
        if m.group(1):
            v = (-v) & 0xffffffff
        if v >= 0x1000000 and not (0x400000 <= v < 0xc00000) and v & 0xffff and v < 0xffff0000 and v != 0x7fffffff:
            out.append(v)
    return list(dict.fromkeys(out))

_idx = None
def port_hits(v):
    global _idx
    if _idx is None:
        _idx = collections.defaultdict(list)
        r = subprocess.run(['grep', '-rnoiE', '--include=*.h', '--include=*.cpp', r'.{0,70}0x0?[0-9a-f]{7,8}\b.{0,40}',
                            os.path.join(W.ROOT, 'native', 'src')], capture_output=True, text=True, errors='replace')
        for ln in r.stdout.split('\n'):
            for m in re.finditer(r'0x0?([0-9a-fA-F]{7,8})\b', ln):
                k = int(m.group(1), 16)
                if len(_idx[k]) < 2:
                    f, _, rest = ln.partition(':')
                    _idx[k].append('%s: %s' % (f.split('native/src/')[-1], rest.split(':', 1)[-1].strip()[:110]))
    return _idx.get(v, [])

def dossier(t):
    sl = tabs.get(t, [])
    opn = [a for a in dict.fromkeys(sl) if led.get(a, [''] * 5)[4] == 'open']
    print('## table %s: %d slots, %d open slot functions' % (t, len(sl), len(opn)))
    known = [(i, label(a)) for i, a in enumerate(sl) if a in names or (led.get(a) and led[a][5])]
    if known:
        print('named / paired slots: ' + '; '.join('%d %s' % k for k in known[:8]))
    for c in sorted(stores.get(t, ()))[:3]:
        sib = [table_label(x) for x in sorted(tab_of_fn.get(c, ())) if x != t]
        print('stored by %s (%s bytes)%s' % (label(c), led.get(c, ['', '?'])[1], '; with tables ' + ', '.join(sib[:5]) if sib else ''))
        cs = sorted(callers.get(c, ()))
        if cs:
            print('   called by: ' + ', '.join(label(x) for x in cs[:5]))
        for v in ids(c)[:6]:
            h = port_hits(v)
            print('   id %08x%s' % (v, ' = ' + ' | '.join(h) if h else ' (not in the port)'))
    seen = set()
    for i, a in enumerate(sl[:40]):
        for v in ids(a)[:8]:
            if v in seen:
                continue
            seen.add(v)
            h = port_hits(v)
            if h:
                print('   slot %d id %08x = %s' % (i, v, h[0]))
        for s in strs.get(a, [])[:3]:
            print('   slot %d string %r' % (i, s[:60]))
    print()

args = [a for a in sys.argv[1:]]
if args and all(re.fullmatch(r'[0-9a-fA-F]{6,8}', a) and len(a) >= 6 and not a.isdigit() for a in args):
    for a in args:
        dossier(W.a8(a))
else:
    n = int(args[0]) if args else 12
    cnt = collections.Counter(c[2][6:] for c in led.values() if c[4] == 'open' and c[2].startswith('table_'))
    print('%d unnamed tables own %d open rows' % (len(cnt), sum(cnt.values())))
    skip = int(os.environ.get('DOSSIER_SKIP', '0'))
    for t, k in cnt.most_common(n + skip)[skip:]:
        print('(%d open rows by owner)' % k)
        dossier(t)
