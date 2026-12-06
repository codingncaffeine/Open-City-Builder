#!/usr/bin/env python3
# Phase 6l step 4, owner and role: whose code each unnamed Windows (GOG 1.1.641) function is, from the Windows build's
# own structure.
#   a class table's class   the class of the named functions only this table holds (its own overrides); failing that, the
#                           class of the named constructor / destructor that stores it and the fewest other tables
#   slot     the function sits in tables of one class only                       role: slot N of TABLE [= Base::Method]
#   ctor     it stores a class table (the one the fewest functions store)        role: stores TABLE
#   helper   everything that refers to it (calls, jumps, taken addresses, tables) belongs to one class; found in rounds,
#            so a helper of a helper counts                                       role: helper (N callers)
#   one function's helper: the same, when the only referrer is one free function  owner: that function
# A table's class can also be given by hand in re/names/win-table-classes.tsv (table, class, evidence, date).
# A function several classes refer to has no owner; its evidence lists the classes ("shared: A x3, B x2").
# The method name of a slot: the name the same slot carries in another table (a base or a sibling), when every named
# function in that slot across the tables agrees on it.
#   python3 -I tools/names/win_owner.py [--holdout]   writes owner / role rows to re/names/win-answers.tsv
#   --holdout: the same rules over NAMED functions, hiding each one's name in turn: the owner the rules give against
#              the class in its name (the precision of every rule; printed, nothing written)
import collections
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

fn, named, base = W.functions(), W.names(), W.base()
callers, callees = W.calls()
tables, slots, writers = W.tables(), W.slots(), W.writers()
jumpers, takers = W.refs()
thunk_of = {}
for a, n in named.items():
    if 'thunk to ' in n:
        thunk_of[a] = n


STORE = re.compile(r'^\s*(?:\*\s*(?:\([^()]*\)\s*)?(?:param_1|this|in_ECX)|(?:param_1|this|in_ECX)\s*\[\s*(?:0x[0-9a-f]+|\d+)\s*\]|\*\s*\([^()]*\)\s*\(\s*(?:\([^()]*\)\s*)?(?:param_1|this|in_ECX)\s*\+\s*(?:0x[0-9a-f]+|\d+)\s*\))\s*=\s*&?PTR_\w+?_(00[0-9a-f]{6})\b', re.M)
FIRST = re.compile(r'^\s*\*\s*(?:\([^()]*\)\s*)?(?:param_1|this|in_ECX)\s*=\s*&?PTR_\w+?_(00[0-9a-f]{6})\b', re.M)
_this = {}


def this_stores(a):
    """(tables the function stores into its own object, the ones it stores at offset 0, in order)"""
    if a not in _this:
        text = W.decompile(a)
        _this[a] = ([m.group(1) for m in STORE.finditer(text)], [m.group(1) for m in FIRST.finditer(text)])
    return _this[a]


# names the class-ID pass gives constructors and creators (re/names/win-ctors.tsv): used to decide table classes
EXTRA, INLINE = {}, set()
_p = os.path.join(W.N, 'win-ctors.tsv')
if os.path.exists(_p):
    for _c in W.rows(_p, skip=0):
        if len(_c) >= 2 and not _c[1].startswith('GZCOM_'):
            EXTRA[W.a8(_c[0])] = _c[1]
            if len(_c) > 3 and _c[3] == 'inline':
                INLINE.add(W.a8(_c[0]))


def name_of(a, hide=None):
    if hide and a in hide:
        return ''
    return named.get(a) or EXTRA.get(a, '')


def cls(a, hide=None):
    """the class a named function's name gives ('' for a free function or a hidden / unnamed one)"""
    n = name_of(a, hide)
    if not n:
        return ''
    return W.class_of(n.replace('non-virtual thunk to ', '').replace('virtual thunk to ', ''))


def table_classes(hide=None):
    """table -> class, by (1) its own destructor slot, (2) the named constructor / destructor that stores it into its
    own object and stores the fewest tables that way, (3) the named functions only this table holds, when they agree"""
    out, how = {}, {}
    # classes read by hand (re/names/win-table-classes.tsv: table, class, evidence, date) come first
    seeds = os.path.join(W.N, 'win-table-classes.tsv')
    if os.path.exists(seeds):
        for c in W.rows(seeds, skip=0):
            if len(c) >= 3 and W.a8(c[0]) in tables:
                out[W.a8(c[0])], how[W.a8(c[0])] = c[1], 'read by hand'
    wr_tables = collections.defaultdict(set)
    for f, ts in writers.items():
        for t in ts:
            wr_tables[t].add(f)
    for t, sl in tables.items():
        if t in out:
            continue
        excl = [s for s in set(sl) if len({x for x, _ in slots[s]}) == 1]
        d = {cls(s, hide) for s in excl if a_method(s, hide) == 'dtor'}
        d.discard('')
        if len(d) == 1:
            out[t], how[t] = d.pop(), 'destructor slot'
            continue
        best = None
        for f in wr_tables.get(t, ()):
            c = cls(f, hide)
            if not c or a_method(f, hide) not in ('ctor', 'dtor'):
                continue
            allst = list(writers[f]) if f in INLINE else this_stores(f)[0]
            if t not in allst:
                continue
            k = len(set(allst))
            if best is None or k < best[0]:
                best = (k, c)
            elif k == best[0] and c != best[1]:
                best = (k, '')
        if best and best[1]:
            out[t], how[t] = best[1], 'constructor'
            continue
        own = {cls(s, hide) for s in excl}
        own.discard('')
        if len(own) == 1:
            out[t], how[t] = own.pop(), 'own slots'
    return out, how


def a_method(a, hide=None):
    if not name_of(a, hide):
        return ''
    p = W.plain(name_of(a, hide))
    c, _, m = p.rpartition('::')
    last = c.rsplit('::', 1)[-1].partition('<')[0]
    return 'ctor' if m == last else 'dtor' if m.startswith('~') else 'method'


_at = None


def related(t, i, anywhere=False):
    """the tables that carry the same virtual at slot i: reached from t through a real function (over 16 bytes, at one
    index everywhere, so not a stub the linker folds) that two tables hold at one index j >= i; the layout up to j is
    then one base class's. anywhere=True: through any index (a common base, which may end before slot i)"""
    global _at
    if _at is None:
        _at = collections.defaultdict(set)
        for t2, sl in tables.items():
            for j, f in enumerate(sl):
                if fn.get(f, 0) > 16 and len({k for _, k in slots[f]}) == 1:
                    _at[(f, j)].add(t2)
    seen, todo = {t}, [t]
    while todo:
        x = todo.pop()
        sl = tables[x]
        for j in range(0 if anywhere else i, len(sl)):
            for y in _at.get((sl[j], j), ()):
                if y not in seen and len(tables[y]) > i:
                    seen.add(y)
                    todo.append(y)
    return seen


def method_of(a, hide=None):
    if a not in named or (hide and a in hide):
        return ''
    n = W.plain(named[a].replace('non-virtual thunk to ', '').replace('virtual thunk to ', ''))
    return n.rsplit('::', 1)[1] if '::' in n else ''


def slot_votes(t, i, hide, anywhere):
    f = tables[t][i]
    got = collections.Counter()
    for t2 in related(t, i, anywhere):
        g = tables[t2][i]
        if g != f and len({k for _, k in slots[g]}) == 1:      # a function at several indexes is a folded stub
            m = method_of(g, hide)
            if m and not m.startswith('~'):
                got[m] += 1
    return got


_vec = {}


def name_index(hide):
    """per table the method name of each slot (functions at one index only), and (index, name) -> tables"""
    key = id(hide) if hide else 0
    if key not in _vec:
        vec, idx = {}, collections.defaultdict(set)
        for t, sl in tables.items():
            v = {}
            for j, f in enumerate(sl):
                if len({k for _, k in slots[f]}) == 1:
                    m = method_of(f, hide)
                    if m and not m.startswith('~'):
                        v[j] = m
                        idx[(j, m)].add(t)
            vec[t] = v
        _vec.clear()
        _vec[key] = (vec, idx)
    return _vec[key]


def same_interface(t, i, hide):
    """tables whose named slots agree with t's at 3 or more positions, one of them at or past slot i, and differ at none"""
    vec, idx = name_index(hide)
    mine = vec[t]
    agree, far = collections.Counter(), set()
    for j, m in mine.items():
        if j == i:
            continue
        for t2 in idx.get((j, m), ()):
            if t2 != t:
                agree[t2] += 1
                if j > i:
                    far.add(t2)
    out = []
    for t2, n in agree.items():
        if n >= 3 and t2 in far and len(tables[t2]) > i:
            v2 = vec[t2]
            if not any(j != i and j in v2 and v2[j] != m for j, m in mine.items()):
                out.append(t2)
    return out


def slot_name(t, i, hide=None):
    """(method name, evidence) of slot i, or ('', why not): from the tables that share this layout through a common
    function at or past the slot; else from the tables whose named slots match this table's (the same interface)"""
    got = slot_votes(t, i, hide, False)
    if got:
        (m, n), total = got.most_common(1)[0], sum(got.values())
        if len(got) == 1 or (total >= 5 and n >= 0.8 * total):
            return m, '%d of %d tables with this layout name the slot so' % (n, total)
        return '', 'slot names differ: ' + ', '.join('%s x%d' % kv for kv in got.most_common(4))
    vec, _ = name_index(hide)
    got = collections.Counter(vec[t2][i] for t2 in same_interface(t, i, hide) if i in vec[t2] and tables[t2][i] != tables[t][i])
    if got:
        (m, n), total = got.most_common(1)[0], sum(got.values())
        if len(got) == 1 or (total >= 5 and n >= 0.8 * total):
            return m, '%d of %d tables of the same interface name the slot so' % (n, total)
        return '', 'slot names differ (same interface): ' + ', '.join('%s x%d' % kv for kv in got.most_common(4))
    return '', ''


def owners(hide=None):
    tclass, thow = table_classes(hide)
    own, role, ev = {}, {}, {}
    todo = [a for a in fn if a not in named or (hide and a in hide)]
    todo_set = set(todo)
    nwriters = collections.Counter(t for ts in writers.values() for t in ts)
    # slots and constructors first
    for a in todo:
        if a in slots:
            cs = {tclass.get(t, 'table_' + t) for t, _ in slots[a]}
            real = {c for c in cs if not c.startswith('table_')}
            if len(cs) == 1:
                t, i = slots[a][0]
                own[a] = cs.pop()
                role[a] = 'slot %d of %s' % (i, t)
            elif len(real) == 1 and all(c.startswith('table_') or c in real for c in cs):
                pass   # tables of one named class and unnamed ones: not decided here
        if a not in own and a in writers:
            allst, first = this_stores(a)
            mine = [t for t in dict.fromkeys(first or allst) if t in tables]
            if mine:
                t = min(mine, key=lambda t: (nwriters[t], t))
                own[a] = tclass.get(t, 'table_' + t)
                role[a] = 'stores %s' % t
    # helpers, in rounds
    def who(r):
        if r.startswith('table:'):
            t = r[6:]
            return tclass.get(t, 'table_' + t)
        if r.startswith('data:'):
            return '?'
        if r in todo_set:
            return own.get(r, '')
        c = cls(r)
        return c if c else 'fn ' + W.plain(named[r]) if r in named else '?'

    referrers = {}
    for a in todo:
        rs = set(callers.get(a, ())) | set(jumpers.get(a, ())) | set(takers.get(a, ()))
        rs |= {'table:' + t for t, _ in slots.get(a, ())}
        rs.discard(a)
        referrers[a] = rs
    changed = True
    rounds = 0
    while changed and rounds < 40:
        changed = False
        rounds += 1
        for a in todo:
            if a in own or not referrers[a]:
                continue
            ws = {who(r) for r in referrers[a]}
            if len(ws) == 1:
                w = ws.pop()
                if w and w != '?':
                    own[a] = w
                    role[a] = 'used only by this owner (%d referrers)' % len(referrers[a])
                    changed = True
    for a in todo:
        if a not in own and referrers[a]:
            cnt = collections.Counter(who(r) or 'unowned' for r in referrers[a])
            ev[a] = 'shared: ' + ', '.join('%s x%d' % kv for kv in cnt.most_common(4))
        elif a not in own:
            ev[a] = 'no referrer'
    return own, role, ev, tclass, thow


def main():
    if '--holdout' in sys.argv:
        import random
        random.seed(6)
        pool = [a for a in named if cls(a) and 'thunk to ' not in named[a] and a in fn]
        res = collections.defaultdict(lambda: [0, 0])
        wrong = []
        for batch in range(4):
            sample = set(random.sample(pool, len(pool) // 20))
            own, role, ev, _, _ = owners(hide=sample)
            for a in sample:
                if a not in own or own[a].startswith('table_'):
                    res['none'][0] += 1
                    continue
                kind = role[a].split()[0]
                o = own[a]
                good = o == cls(a)
                res[kind][0 if good else 1] += 1
                if not good:
                    wrong.append((a, named[a][:60], o, role[a]))
        # the slot's method name, for the hidden functions that sit in one table's slot
        sn = [0, 0, 0]
        bad = []
        tier = collections.Counter()
        for a in sample:
            if a in slots and method_of(a) and not method_of(a).startswith('~'):
                t, i = slots[a][0]
                m, why = slot_name(t, i, sample)
                kind = 2 if not m else 0 if m == method_of(a) else 1
                sn[kind] += 1
                tier['%s %s' % ('interface' if 'interface' in why else 'layout', ('right', 'wrong', 'none')[kind])] += 1
                if kind == 1:
                    bad.append((a, named[a][:50], m, t, i, why))
        print('slot method name (last batch): right %d, wrong %d, no single name %d' % tuple(sn))
        print('   ', dict(tier))
        for b in bad[:25]:
            print('    name:', *b)
        for k, (g, b) in sorted(res.items()):
            print('%-8s right %4d  wrong %4d' % (k, g, b))
        for w in wrong[:40]:
            print('   ', *w)
        return
    own, role, ev, tclass, thow = owners()
    out = []
    for a in sorted(base):
        if a in own or a in ev:
            r = role.get(a, '')
            e = ev.get(a, '')
            if a in slots and a in own:
                t, i = slots[a][0]
                m, why = slot_name(t, i)
                if m:
                    r += ' = ' + m
                e = why
            out.append(dict(address=a, owner=own.get(a, ''), role=r, evidence=e))
    W.write_answers('win_owner.py', out)
    n = sum(1 for r in out if r['owner'])
    by = collections.Counter(r['role'].split()[0] for r in out if r['owner'])
    unnamed_t = sum(1 for r in out if r['owner'].startswith('table_'))
    print('owner found for %d of %d (%s); %d of them in a table whose class has no name yet' % (n, len(base), ', '.join('%s %d' % kv for kv in by.most_common()), unnamed_t))
    print('tables with a class: %d of %d (%s)' % (len(tclass), len(tables), ', '.join('%s %d' % kv for kv in collections.Counter(thow.values()).most_common())))
    with_name = sum(1 for r in out if ' = ' in r['role'])
    print('slots with a method name from the other tables: %d' % with_name)


if __name__ == '__main__':
    main()
