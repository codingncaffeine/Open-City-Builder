#!/usr/bin/env python3
# Phase 6l: open Windows functions that only answered code uses. A function whose every static user (direct callers,
# jumps into it, the code that takes its address, the functions that store a class table holding it) is already
# answered not-needed / unreached inherits not-needed; when the users are replaced library or platform code (alone or
# with not-needed ones) it inherits replaced: a helper of code the port answers otherwise. A function a named function
# uses, one held by data, or one in a table no code stores is left alone. Runs to a fixed point.
# Check on the rows readers answered that fit the rule: 372 replaced, 28 covered, 20 wired, 11 compiler of 432
# (a wired one is a helper the port happens to have as well; none is code the port lacks).
#   python3 -I tools/names/win_inherit.py     writes answers (tool win_inherit.py), then win_ledger.py
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

TOOL = 'win_inherit.py'
DEAD = {'not-needed', 'unreached'}
led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
callers, _ = W.calls()
jumpers, takers = W.refs()
slots = W.slots()
stores = collections.defaultdict(set)
for w, ts in W.writers().items():
    for t in ts:
        stores[t].add(w)

def users(a):
    r = set(callers.get(a, ())) | set(jumpers.get(a, ())) | set(takers.get(a, ()))
    for t, _i in slots.get(a, ()):
        if not stores.get(t):
            return None                     # a table held by data: its users are not known
        r |= stores[t]
    r.discard(a)
    return r

def verdict(a, ans):
    r = users(a)
    if not r:
        return None
    kinds = set()
    for x in r:
        if x not in ans:                    # a named function, or a pointer held in data
            return None
        kinds.add(ans[x])
    if kinds <= DEAD:
        return 'not-needed'
    if kinds <= DEAD | {'replaced'}:
        return 'replaced'
    return None

ans = {a: ('open' if c[7] == TOOL else c[4]) for a, c in led.items()}
got = {}
while True:
    new = {a: verdict(a, ans) for a, k in ans.items() if k == 'open'}
    new = {a: v for a, v in new.items() if v}
    if not new:
        break
    got.update(new)
    ans.update(new)
out = []
for a, v in sorted(got.items()):
    us = sorted(users(a))
    out.append(dict(address=a, answer=v, port='', evidence='used only by %d function%s answered %s (%s%s)' % (
        len(us), '' if len(us) == 1 else 's', ' / '.join(sorted({ans[x] for x in us})), ', '.join(us[:4]), ' ...' if len(us) > 4 else '')))
W.write_answers(TOOL, out)
print('%d answers' % len(out), dict(collections.Counter(r['answer'] for r in out)))
