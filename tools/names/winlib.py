#!/usr/bin/env python3
# Phase 6l, shared readers: the Windows (GOG 1.1.641) build's own structure and the port's definitions. Nothing here
# reads another build. Used by win_ledger.py and the passes of the phase.
#   functions()   address -> body bytes                  calls()      (callers, callees) by function
#   tables()      class table -> its slots               writers()    function -> tables whose address it stores
#   refs()        (jumpers, takers): functions reached by a jump from another function; functions whose address code
#                 or data outside the class tables holds
#   strings()     function -> its string literals        names()      the names the map already holds (read only)
#   port_defs()   the port's out-of-line definitions (file, line, name, Windows address the map gives or '')
import bisect
import collections
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
N = os.path.join(ROOT, 're', 'names')
DEEP = os.path.join(ROOT, 'scratch', 'downloads', 'sc4-research-win', 'artifacts', 'code', 'SimCity4-deep')
WX = os.path.join(DEEP, 'functions')
EXE = os.path.join(ROOT, 'scratch', 'testbed', 'game', 'Apps', 'SimCity 4.exe')
BASE = os.path.join(N, 'win-base.tsv')
ANSWERS = os.path.join(N, 'win-answers.tsv')
RULES = os.path.join(N, 'unnecessary.tsv')
LEDGER = os.path.join(N, 'win-ledger.tsv')
ANSWER_KINDS = ('ported', 'wired', 'covered', 'compiler', 'replaced', 'not-needed', 'unreached')   # strongest first
RULE_KINDS = {'win': 'not-needed', 'win-replaced': 'replaced', 'win-notneeded': 'not-needed', 'win-unreached': 'unreached'}
_memo = {}


def memo(f):
    def g():
        if f.__name__ not in _memo:
            _memo[f.__name__] = f()
        return _memo[f.__name__]
    return g


def rows(path, skip=1):
    with open(path, encoding='utf-8', errors='replace') as f:
        for i, line in enumerate(f):
            if i >= skip and line.strip() and not line.startswith('#'):
                yield line.rstrip('\n').split('\t')


def a8(s):
    return s.strip().lower().zfill(8)


@memo
def functions():
    return {a8(c[0]): (int(c[2]) if c[2].isdigit() else 0) for c in rows(os.path.join(DEEP, 'functions.tsv'))}


@memo
def thunks():
    return {a8(c[0]) for c in rows(os.path.join(DEEP, 'functions.tsv')) if len(c) > 3 and c[3] == 'true'}


@memo
def _starts():
    return sorted(int(a, 16) for a in functions())


def owner_of(addr):
    """the function whose body holds this address, or None"""
    st = _starts()
    i = bisect.bisect_right(st, addr) - 1
    if i < 0:
        return None
    s = '%08x' % st[i]
    return s if addr < st[i] + max(functions()[s], 1) else None


@memo
def calls():
    callers, callees = collections.defaultdict(set), collections.defaultdict(list)
    for c in rows(os.path.join(DEEP, 'calls.tsv')):
        if len(c[2]) > 8:
            continue          # an import
        callers[a8(c[2])].add(a8(c[0]))
        callees[a8(c[0])].append((int(c[1], 16), a8(c[2])))
    for k in callees:
        callees[k].sort()
    return callers, callees


@memo
def tables():
    out = {}
    for line in open(os.path.join(ROOT, 're', 'map', 'vtables.tsv')):
        c = line.split()
        out[a8(c[0])] = [a8(s) for s in c[3].split(',')]
    return out


@memo
def writers():
    out = collections.defaultdict(set)
    for line in open(os.path.join(ROOT, 're', 'map', 'vtables.tsv')):
        c = line.split()
        if c[2] != '-':
            for w in c[2].split(','):
                out[a8(w)].add(a8(c[0]))
    return out


@memo
def slots():
    out = collections.defaultdict(list)
    for t, sl in tables().items():
        for i, s in enumerate(sl):
            out[s].append((t, i))
    return out


@memo
def refs():
    fn = functions()
    tabset = set()
    for t, sl in tables().items():
        b = int(t, 16)
        tabset.update(b + 4 * i for i in range(len(sl)))
    jumpers, takers = collections.defaultdict(set), collections.defaultdict(set)
    for c in rows(os.path.join(DEEP, 'references.tsv')):
        to = c[1]
        if len(to) != 8 or 'CALL' in c[2]:
            continue
        to = a8(to)
        if to not in fn:
            continue
        try:
            fr = int(c[0], 16)
        except ValueError:
            continue
        o = owner_of(fr)
        if 'JUMP' in c[2]:
            if o and o != to:
                jumpers[to].add(o)
        elif c[2] == 'DATA':
            if o:
                takers[to].add(o)
            elif fr not in tabset:
                takers[to].add('data:%08x' % fr)
    # pointers held in data (the export lists them apart from the code's references)
    for c in rows(os.path.join(DEEP, 'data-references.tsv')):
        to = a8(c[1]) if len(c[1]) <= 8 else ''
        if to not in fn:
            continue
        try:
            fr = int(c[0], 16)
        except ValueError:
            continue
        if fr not in tabset and owner_of(fr) is None:
            takers[to].add('data:%08x' % fr)
    return jumpers, takers


@memo
def strings():
    out = collections.defaultdict(list)
    for c in rows(os.path.join(DEEP, 'string-references.tsv')):
        if len(c) > 3 and c[3] not in out[a8(c[0])]:
            out[a8(c[0])].append(c[3])
    return out


@memo
def names():
    out = {}
    for line in open(os.path.join(N, 'locked.tsv'), encoding='utf-8', errors='replace'):
        c = line.rstrip('\n').split('\t')
        if len(c) >= 2 and not line.startswith('#'):
            out[a8(c[0])] = c[1]
    return out


def plain(name):
    """a name without its argument list and qualifiers: Class::Method. "(anonymous namespace)::" is dropped first: its
    parenthesis used to cut every anonymous-namespace function to nothing, so the port's coverage never listed them."""
    return name.replace('(anonymous namespace)::', '').partition('(')[0].strip()


def class_of(name):
    p = plain(name)
    return p.rsplit('::', 1)[0] if '::' in p else ''


@memo
def port_defs():
    out = []
    for c in rows(os.path.join(N, 'port-windows.tsv')):
        if len(c) >= 4:
            out.append((c[0], int(c[1]), c[2], a8(c[3]) if c[3] else ''))
    return out


@memo
def base():
    """the functions the phase started with (address -> bytes); written once from windows_side.py's open list"""
    if not os.path.exists(BASE):
        src = os.path.join(N, 'windows-side.tsv')
        if not os.path.exists(src):
            sys.exit('run tools/names/windows_side.py first (it writes re/names/windows-side.tsv)')
        with open(BASE, 'w', encoding='utf-8') as f:
            f.write('address\tbytes\n')
            for c in rows(src):
                f.write('%s\t%s\n' % (a8(c[0]), c[1]))
    return {a8(c[0]): int(c[1]) for c in rows(BASE)}


def load_rules(path=RULES):
    """the Windows rules: (answer, low, high, reason)"""
    out = []
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        if line.startswith('#') or not line.strip():
            continue
        c = line.rstrip('\n').split('\t')
        if c[0] in RULE_KINDS:
            if len(c) < 3 or not c[2].strip():
                sys.exit('%s:%d: a rule needs its reason' % (path, n))
            lo, _, hi = c[1].partition('-')
            out.append((RULE_KINDS[c[0]], int(lo, 16), int(hi or lo, 16), c[2]))
    return out


OWNER_KINDS = {'own-replaced': 'replaced', 'own-notneeded': 'not-needed'}


def load_owner_rules(path=RULES):
    """rules by owner class (the structure pass's owner; a trailing * matches a prefix): (answer, pattern, reason)"""
    out = []
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        c = line.rstrip('\n').split('\t')
        if c[0] in OWNER_KINDS:
            if len(c) < 3 or not c[2].strip():
                sys.exit('%s:%d: a rule needs its reason' % (path, n))
            out.append((OWNER_KINDS[c[0]], c[1], c[2]))
    return out


def owner_rule(rules, owner):
    for ans, pat, reason in rules:
        if owner == pat or (pat.endswith('*') and owner.startswith(pat[:-1])):
            return ans, pat, reason
    return None


def load_answers(path=ANSWERS):
    out = []
    if os.path.exists(path):
        for c in rows(path, skip=0):
            c += [''] * (7 - len(c))
            out.append(dict(address=a8(c[0]), answer=c[1], port=c[2], owner=c[3], role=c[4], evidence=c[5], tool=c[6]))
    return out


def write_answers(tool, new):
    """replaces every row the tool wrote before with `new` (dicts: address, answer, port, owner, role, evidence)"""
    keep = [r for r in load_answers() if r['tool'] != tool]
    for r in new:
        keep.append(dict(address=a8(r['address']), answer=r.get('answer', ''), port=r.get('port', ''),
                         owner=r.get('owner', ''), role=r.get('role', ''), evidence=r.get('evidence', ''), tool=tool))
    keep.sort(key=lambda r: (r['tool'], r['address']))
    tmp = ANSWERS + '.new'
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write('# address\tanswer\tport function (file:line name)\towner\trole\tevidence\ttool (phase 6l; written by the passes)\n')
        for r in keep:
            f.write('\t'.join(r[k] for k in ('address', 'answer', 'port', 'owner', 'role', 'evidence', 'tool')) + '\n')
    os.replace(tmp, ANSWERS)


@memo
def pops():
    """function -> the bytes of arguments it removes at return (`ret N`), from the exe's shape census; absent = unknown"""
    out = {}
    path = os.path.join(ROOT, 'scratch', 'classes', 'shapes.tsv')
    for c in rows(path, skip=0):
        if len(c) >= 3 and c[2].isdigit():
            out[a8(c[0])] = int(c[2])
    return out


def arg_bytes(args):
    """the stack bytes of a port method's argument list as the Windows compiler passes them, or None when a parameter's
    size is not plain (a class by value)"""
    a = args.strip()
    a = a[1:a.rfind(')')] if a.startswith('(') else a
    if a.strip() in ('', 'void'):
        return 0
    parts, depth, cur = [], 0, ''
    for ch in a:
        if ch in '<(':
            depth += 1
        elif ch in '>)':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(cur)
            cur = ''
        else:
            cur += ch
    parts.append(cur)
    total = 0
    for p in parts:
        p = p.strip()
        if p == '...':
            return None
        if '*' in p or '&' in p or '(' in p:
            total += 4
            continue
        q = p.replace('const ', '').replace('unsigned ', '').replace('signed ', '').replace('std::', '').strip()
        if q in ('double', 'long long', 'int64_t', 'uint64_t', 'int64', 'uint64'):
            total += 8
        elif q in ('int', 'long', 'bool', 'char', 'short', 'float', 'uint32_t', 'int32_t', 'uint16_t', 'int16_t', 'uint8_t', 'int8_t',
                   'size_t', 'wchar_t', 'char16_t', 'uint32', 'int32', 'uint16', 'int16', 'uint8', 'int8', ''):
            total += 4
        elif q.startswith('e') or q.startswith('t') or 'Type' in q or 'Enum' in q or '::e' in q or 'Flags' in q:
            total += 4          # the code base's enum naming (eGDTextureTarget, tZoom...)
        else:
            return None
    return total


def decompile(a):
    try:
        return open(os.path.join(WX, a + '.c'), encoding='utf-8', errors='replace').read()
    except OSError:
        return ''
