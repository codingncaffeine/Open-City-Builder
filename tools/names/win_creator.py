#!/usr/bin/env python3
# Phase 6l (s123): class creators. An open Windows function that only allocates an object and runs a NAMED
# constructor is the creator the class factory registers for that class. The port has one definition per class for
# it: GZCOM_Create<Class>, or <Director>::Create<Class>. This wires the two when exactly one free port creator of that
# class exists; anything else is left open.
#   python3 -I tools/names/win_creator.py     writes answers (tool win_creator.py), then win_ledger.py
import collections, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

TOOL = 'win_creator.py'
names = W.names()
callers, callees = W.calls()
led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
claimed = set()
for a, c in led.items():
    if c[4] in ('wired', 'ported') and c[5] and c[7] != TOOL:
        claimed.add(c[5].split(' ', 1)[0])
creators = collections.defaultdict(list)
for f, line, name, win in W.port_defs():
    m = re.match(r'(?:\w+::)?(?:GZCOM_)?Create(?:c)?(\w+)$', name)
    if m and not win and '%s:%d' % (f, line) not in claimed:
        creators[m.group(1).lower().lstrip('c')].append((f, line, name))
out = []
for a, c in led.items():
    if c[4] != 'open' and c[7] != TOOL:
        continue
    size = int(c[1]) if c[1].isdigit() else 999
    if size > 70:
        continue
    d = W.decompile(a)
    cs = [x for _, x in callees.get(a, ())]
    ctors = []
    for x in cs:
        n = W.plain(names.get(x, ''))
        if '::' in n and n.rsplit('::', 1)[0].split('::')[-1] == n.rsplit('::', 1)[1]:
            ctors.append(n.rsplit('::', 1)[1])
    if len(ctors) != 1 or d.count('(') > 14 or 'FUN_005e55e0' not in d and 'open_0090cf9a' not in d and '_malloc' not in d:
        continue
    cls = ctors[0]
    got = creators.get(cls.lower().lstrip('c'), [])
    if len(got) == 1:
        f, line, name = got[0]
        out.append(dict(address=a, answer='wired', port='%s:%d %s' % (f, line, name),
                        evidence='creator: allocates the object and runs %s::%s, nothing else; the one free port creator of that class' % (cls, cls)))
W.write_answers(TOOL, out)
print('%d creators wired' % len(out))
