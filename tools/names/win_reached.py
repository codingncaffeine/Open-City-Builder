#!/usr/bin/env python3
# Phase 6l (s124; USER: "let's start on the reached rows"): the open Windows functions a retail run reached, read with
# the port side on the page. A row is shown under its caller: the Windows body, then the port function its caller is
# paired with (where the port either calls its own version of the row or carries the code inline).
#   python3 -I tools/names/win_reached.py --next 24      writes re/names/reached/sheet.md (rows R01.., grouped by caller)
#   python3 -I tools/names/win_reached.py --take         reads re/names/reached/verdicts.tsv:
#       Rnn <TAB> wired <TAB> file:line Name <TAB> evidence      the port function it is
#       Rnn <TAB> covered <TAB> = <TAB> evidence                 its code is inside the caller's port function shown
#       Rnn <TAB> covered | replaced | compiler | not-needed <TAB> [file:line Name] <TAB> evidence
#       Rnn <TAB> missing <TAB> <TAB> what the port lacks        goes to re/names/reached-missing.tsv, the porting list
#       Rnn <TAB> n                                              left open, shown again only with --again
# Known rows (functions a reader wired, shown the same way) are mixed in; --take refuses the sheet when one of them is
# wired to another definition. Then win_hand.py and win_ledger.py.
import collections, datetime, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W          # noqa: E402
import packet               # noqa: E402
import win_confirm as C     # noqa: E402

DIR = os.path.join(W.N, 'reached')
SEEN = os.path.join(W.N, 'reached-seen.tsv')
MISSING = os.path.join(W.N, 'reached-missing.tsv')
HEAD = int(os.environ.get('REACHED_LINES', '14'))
PORT_HEAD = int(os.environ.get('REACHED_PORT_LINES', '30'))
KINDS = ('wired', 'covered', 'replaced', 'compiler', 'not-needed', 'missing', 'n')

def nxt(n):
    led = C.ledger()
    seen = set() if '--again' in sys.argv else ({c[0] for c in W.rows(SEEN, skip=0)} if os.path.exists(SEEN) else set())
    ran = {W.a8(c[0]) for c in W.rows(os.path.join(W.N, 'win-cover.tsv'))}
    port_of = {}
    for f, line, name, win in W.port_defs():
        if win:
            port_of[W.a8(win)] = '%s:%d %s' % (f, line, name)
    for a, c in led.items():
        if c[4] == 'wired' and c[5]:
            port_of[a] = c[5]
    w = packet.World()
    tabs, names = W.tables(), W.names()
    pairs = {}
    for c in W.rows(os.path.join(W.N, 'win-pair.tsv')):
        if len(c) >= 3:
            pairs[c[0]] = ['%s (%s)' % (c[i].replace('native/src/', ''), c[i + 1]) for i in range(1, len(c) - 1, 2)][:3]
    def caller_of(a):
        m = re.match(r'called at run time from ([0-9a-f]{8})', led[a][3])
        cs = ([m.group(1)] if m else []) + sorted(w.S.callers_of.get(a, ()))
        for c in cs:
            if c in port_of:
                return c
        return cs[0] if cs else ''
    groups = collections.defaultdict(list)
    for a, c in led.items():
        if c[4] == 'open' and a in ran and a not in seen:
            groups[caller_of(a)].append(a)
    order = sorted(groups, key=lambda k: (k not in port_of, -len(groups[k]), k))
    real = []
    for k in order:
        for a in sorted(groups[k]):
            if len(real) < n:
                real.append((k, a, None))
    rnd = random.Random(len(seen) * 7919 + len(real))
    pool = [a for a, c in led.items() if c[7] in C.READERS and c[4] == 'wired' and c[5] and a in ran]
    for a in rnd.sample(pool, min(len(pool), max(2, n // 6))):
        real.append((caller_of(a), a, led[a][5]))
    real.sort(key=lambda t: (t[0] not in port_of, t[0], rnd.random()))
    try:
        pops = W.pops()
    except Exception:
        pops = {}
    os.makedirs(DIR, exist_ok=True)
    out, key, last = ['# Reached rows: what is each Windows function in the port? Rows are grouped under their caller.', ''], [], None
    for i, (k, a, truth) in enumerate(real, 1):
        rid = 'R%02d' % i
        if k != last:
            last = k
            out.append('## caller %s%s' % (w.label(k, {}) if k else '(none known)', '' if k in port_of else '  (no port function known)'))
            if k in port_of:
                out.append('PORT ' + port_of[k].replace('native/src/', ''))
                out.extend('    ' + l.strip() for l in C.cap(C.port_body(port_of[k].split(' ', 1)[0]), PORT_HEAD))
            out.append('')
        key.append('%s\t%s\t%s\t%s' % (rid, a, port_of.get(k, ''), truth or ''))
        cs = [c for c in sorted(w.S.callers_of.get(a, ())) if c != k]
        out.append('### %s  (%s bytes%s%s)' % (rid, w.sizes.get(a, '?'), ', pops %d' % pops[a] if a in pops else '',
                                             ', class hint ' + led[a][2] if led[a][2] and not truth else ''))
        if cs:
            out.append('also called by: ' + ', '.join(w.label(c, {}) for c in cs[:5]) + (' ... %d more' % (len(cs) - 5) if len(cs) > 5 else ''))
        text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
        raw = W.decompile(a)
        hints = []
        for t in dict.fromkeys(re.findall(r'&PTR_(?:FUN|PTR|thunk_FUN_[0-9a-f]{8})_(00[0-9a-f]{6})', raw)):
            named = [names[x] for x in tabs.get(t, ()) if x in names and '::' in names[x]]
            if named:
                hints.append('%s holds %s' % (t, ', '.join(dict.fromkeys(W.plain(x)[:60] for x in named[:3]))))
        if hints:
            out.append('class tables stored: ' + '; '.join(hints[:3]))
        if a in pairs:
            out.append('ranker: ' + ' | '.join(pairs[a]))
        out.extend(C.cap(text, HEAD))
        out.append('')
    open(os.path.join(DIR, 'sheet.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'sheet.key'), 'w').write('\n'.join(key) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    left = sum(len(v) for v in groups.values())
    print('%d rows (%d of the %d reached open rows, %d known) in re/names/reached/sheet.md' % (
        len(real), sum(1 for r in real if not r[2]), left, sum(1 for r in real if r[2])))

def take():
    key = {c[0]: c + [''] * (4 - len(c)) for c in W.rows(os.path.join(DIR, 'sheet.key'), skip=0)}
    ver = {c[0]: c + [''] * (4 - len(c)) for c in W.rows(os.path.join(DIR, 'verdicts.tsv'), skip=0) if len(c) >= 2}
    missing = [k for k in key if k not in ver]
    if missing:
        sys.exit('no verdict for: ' + ' '.join(missing))
    defs = {('%s:%d' % (f, line), name) for f, line, name, win in W.port_defs()}
    ok = n = wrong = 0
    for k, c in key.items():
        v = ver[k]
        if v[1] not in KINDS:
            sys.exit('%s: the answer is one of %s' % (k, ', '.join(KINDS)))
        if v[2].strip() == '=':
            v[2] = c[2]
        if v[1] != 'n' and not v[3].strip():
            sys.exit('%s: an answer needs its evidence' % k)
        if v[1] == 'wired' and not v[2].strip():
            sys.exit('%s: wired names the port function' % k)
        if v[2].strip():
            if not v[2].startswith('native/src/'):
                v[2] = 'native/src/' + v[2]
            where, _, name = v[2].partition(' ')
            if (where, name) not in defs:
                sys.exit('%s: the port does not define %s' % (k, v[2]))
        if c[3]:
            n += 1
            same = v[1] == 'wired' and v[2] == c[3]
            ok += same
            if not same:
                print('known row %s: said %s %s, truth wired %s' % (k, v[1], v[2], c[3]))
                wrong += v[1] == 'wired'
    print('known rows: %d of %d right, %d wired to another definition' % (ok, n, wrong))
    if wrong:
        sys.exit('a known row is wired to the wrong definition: nothing taken, read the sheet again')
    today = datetime.date.today().isoformat()
    cnt = collections.Counter()
    with open(os.path.join(W.N, 'win-hand.tsv'), 'a', encoding='utf-8') as hand, open(SEEN, 'a', encoding='utf-8') as seen, \
            open(MISSING, 'a', encoding='utf-8') as miss:
        for k, c in key.items():
            if c[3]:
                continue
            v = ver[k]
            seen.write('%s\t%s\n' % (c[1], v[1]))
            cnt[v[1]] += 1
            if v[1] == 'missing':
                miss.write('%s\t%s\t%s\t%s\n' % (c[1], c[2], v[3].strip(), today))
            elif v[1] != 'n':
                hand.write('%s\t%s\t%s\t%s\t%s\n' % (c[1], v[1], v[2].strip(), v[3].strip(), today))
    print('taken:', dict(cnt))

if __name__ == '__main__':
    if '--next' in sys.argv:
        nxt(int(sys.argv[sys.argv.index('--next') + 1]))
    elif '--take' in sys.argv:
        take()
    else:
        sys.exit('see the header')
