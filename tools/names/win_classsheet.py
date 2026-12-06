#!/usr/bin/env python3
# Phase 6l (s124): class sheets. The confirm queue asks about one candidate per row and dries up where the ranker's
# pool misses; here one class is read at a time: every open Windows function the structure pass gives to the class,
# beside every definition of that class in the port that no Windows function is paired with yet.
#   python3 -I tools/names/win_classsheet.py --next [CLASS]   writes re/names/owner/sheet.md (rows R01.., port list P01..)
#   python3 -I tools/names/win_classsheet.py --take           reads re/names/owner/verdicts.tsv:
#                                                        Rnn <TAB> Pnn | file:line Name | covered | replaced | compiler | n <TAB> evidence
# Known rows are mixed in: functions of the class a reader already paired, with their definition back in the port
# list. --take refuses the sheet when a known row is given another definition. A Pnn answer becomes a wired row of
# re/names/win-hand.tsv; an n leaves the row open and it is not shown again. Then win_hand.py and win_ledger.py.
import collections, datetime, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W          # noqa: E402
import packet               # noqa: E402
import win_confirm as C     # noqa: E402

DIR = os.path.join(W.N, 'owner')
SEEN = os.path.join(W.N, 'owner-seen.tsv')
ROWS = int(os.environ.get('OWNER_ROWS', '30'))
HEAD = int(os.environ.get('OWNER_LINES', '10'))
PORT_HEAD = int(os.environ.get('OWNER_PORT_LINES', '5'))
OTHER = ('covered', 'replaced', 'compiler')

def cls_of(name):
    p = name.split('::')
    return p[-2] if len(p) >= 2 else ''

def nxt(want):
    led = C.ledger()
    seen = {c[0] for c in W.rows(SEEN, skip=0)} if os.path.exists(SEEN) else set()
    taken = {c[5].split(' ', 1)[0] for c in led.values() if c[5]}
    free = collections.defaultdict(list)
    alld = collections.defaultdict(dict)
    for f, line, name, win in W.port_defs():
        k = cls_of(name)
        loc = '%s:%d' % (f, line)
        alld[k][loc] = name
        if k and not win and loc not in taken:
            free[k].append((loc, name))
    files_of = collections.defaultdict(set)
    for f, line, name, win in W.port_defs():
        if cls_of(name):
            files_of[cls_of(name)].add(f)
    helpers = collections.defaultdict(list)       # free functions of the class's own source files
    for f, line, name, win in W.port_defs():
        loc = '%s:%d' % (f, line)
        if '::' not in name and f.endswith('.cpp') and not win and loc not in taken:
            for k, fs in files_of.items():
                if f in fs and len(fs) <= 14:
                    helpers[k].append((loc, name))
    opn = collections.defaultdict(list)
    for a, c in led.items():
        if c[4] == 'open' and c[2] and a not in seen:
            opn[c[2]].append(a)
    if want:
        owner = want
    else:
        ranked = sorted(opn, key=lambda k: -min(len(opn[k]), len(free.get(k, ())) + 3) if free.get(k) else 0)
        owner = ranked[0] if ranked and free.get(ranked[0]) else None
    if not owner or not opn.get(owner):
        sys.exit('no class left with open rows and free port definitions')
    rows = sorted(opn[owner])[:ROWS]
    rnd = random.Random(len(seen) * 7919 + len(rows))
    pool = [a for a, c in led.items() if c[2] == owner and c[7] in C.READERS and c[4] == 'wired' and c[5]
            and c[5].split(' ', 1)[0] in alld[owner]]
    ctl = rnd.sample(pool, min(len(pool), max(2, len(rows) // 6)))
    ports = list(free[owner]) + helpers.get(owner, [])[:60] + [(led[a][5].split(' ', 1)[0], led[a][5].split(' ', 1)[1]) for a in ctl]
    ports = sorted(set(ports))
    pid = {loc: 'P%02d' % i for i, (loc, _n) in enumerate(ports, 1)}
    items = [(a, None) for a in rows] + [(a, pid[led[a][5].split(' ', 1)[0]]) for a in ctl]
    rnd.shuffle(items)
    w = packet.World()
    try:
        pops = W.pops()
    except Exception:
        pops = {}
    os.makedirs(DIR, exist_ok=True)
    out = ['# Owner sheet: class %s. For each row R: the port definition P it is, or covered / replaced / compiler, or n.' % owner,
           '', '## Port definitions of the class with no Windows function yet', '']
    for loc, name in ports:
        body = C.port_body(loc)
        out.append('%s  %s  %s' % (pid[loc], loc.replace('native/src/', ''), name))
        out.extend('      ' + l.strip() for l in C.cap(body, PORT_HEAD)[:PORT_HEAD + 3])
    out += ['', '## Open Windows functions of the class', '']
    key = []
    for i, (a, truth) in enumerate(items, 1):
        rid = 'R%02d' % i
        key.append('%s\t%s\t%s' % (rid, a, truth or ''))
        cs = sorted(w.S.callers_of.get(a, ()))
        role = led[a][3] if not truth else ''
        out.append('### %s  (%s bytes%s)%s' % (rid, w.sizes.get(a, '?'), ', pops %d' % pops[a] if a in pops else '',
                                             '  ' + re.sub(r'\b[0-9a-f]{8}\b', '', role)[:90] if role.startswith('slot') else ''))
        if cs:
            out.append('called by: ' + ', '.join(w.label(c, {}) for c in cs[:5]) + (' ... %d more' % (len(cs) - 5) if len(cs) > 5 else ''))
        text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
        out.extend(C.cap(text, HEAD))
        out.append('')
    open(os.path.join(DIR, 'sheet.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'sheet.key'), 'w').write('\n'.join(key) + '\n')
    open(os.path.join(DIR, 'ports.key'), 'w').write('\n'.join('%s\t%s %s' % (pid[loc], loc, name) for loc, name in ports) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    print('class %s: %d rows (%d open of %d, %d known), %d port definitions in re/names/owner/sheet.md' % (
        owner, len(items), len(rows), len(opn[owner]), len(ctl), len(ports)))

def take():
    key = {c[0]: c + [''] * (3 - len(c)) for c in W.rows(os.path.join(DIR, 'sheet.key'), skip=0)}
    ports = {c[0]: c[1] for c in W.rows(os.path.join(DIR, 'ports.key'), skip=0)}
    ver = {c[0]: c for c in W.rows(os.path.join(DIR, 'verdicts.tsv'), skip=0) if len(c) >= 2}
    missing = [k for k in key if k not in ver]
    if missing:
        sys.exit('no verdict for: ' + ' '.join(missing))
    defs = {'%s:%d %s' % (f, line, name) for f, line, name, win in W.port_defs()}
    for k, v in ver.items():                # a port definition outside the sheet's list: file:line Name
        if ' ' in v[1] and ':' in v[1]:
            full = v[1] if v[1].startswith('native/src/') else 'native/src/' + v[1]
            if full not in defs:
                sys.exit('%s: the port does not define %s' % (k, v[1]))
            ports['@' + k] = full
            v[1] = '@' + k
    used = collections.Counter(v[1] for k, v in ver.items() if v[1] in ports)
    twice = [p for p, n in used.items() if n > 1]
    if twice:
        sys.exit('a port definition answers one row only: ' + ' '.join(twice))
    ok = n = wrong = 0
    for k, c in key.items():
        v = ver[k]
        if v[1] not in ports and v[1] not in OTHER and v[1] != 'n':
            sys.exit('%s: the verdict is a Pnn of the sheet, n, %s' % (k, ', '.join(OTHER)))
        if v[1] != 'n' and not (len(v) > 2 and v[2].strip()):
            sys.exit('%s: an answer needs its evidence' % k)
        if c[2]:
            n += 1
            ok += v[1] == c[2]
            if v[1] != c[2]:
                print('known row %s: said %s, truth %s (%s)' % (k, v[1], c[2], ports[c[2]]))
                wrong += v[1] != 'n'
    print('known rows: %d of %d right, %d wrong answers' % (ok, n, wrong))
    if wrong:
        sys.exit('a known row got a wrong answer: nothing taken, read the sheet again')
    today = datetime.date.today().isoformat()
    cnt = collections.Counter()
    with open(os.path.join(W.N, 'win-hand.tsv'), 'a', encoding='utf-8') as hand, open(SEEN, 'a', encoding='utf-8') as seen:
        for k, c in key.items():
            if c[2]:
                continue
            v = ver[k]
            seen.write('%s\t%s\n' % (c[1], v[1]))
            if v[1] in ports:
                hand.write('%s\twired\t%s\t%s\t%s\n' % (c[1], ports[v[1]], v[2].strip(), today)); cnt['wired'] += 1
            elif v[1] in OTHER:
                hand.write('%s\t%s\t\t%s\t%s\n' % (c[1], v[1], v[2].strip(), today)); cnt[v[1]] += 1
            else:
                cnt['n'] += 1
    print('taken:', dict(cnt))

if __name__ == '__main__':
    if '--next' in sys.argv:
        i = sys.argv.index('--next')
        nxt(sys.argv[i + 1] if len(sys.argv) > i + 1 else None)
    elif '--take' in sys.argv:
        take()
    else:
        sys.exit('see the header')
