#!/usr/bin/env python3
# Phase 6l (s124): file sheets. A helper function has no class of its own to be found by; what places it is the port
# source file its callers live in. One port file at a time: its definitions that no Windows function is paired with
# yet, and the open Windows functions whose paired callers (or callees) are defined in that file.
#   python3 -I tools/names/win_filesheet.py --list            port files by the number of such open rows
#   python3 -I tools/names/win_filesheet.py --next [FILE]     writes re/names/filesheet/sheet.md (rows R01.., port list P01..)
#   python3 -I tools/names/win_filesheet.py --batch [SKIP]    several small files on one sheet (no known rows)
#   python3 -I tools/names/win_filesheet.py --take            verdicts.tsv: Rnn <TAB> Pnn | file:line Name | covered | replaced | compiler | n <TAB> evidence
# Rows already shown are not shown again. Known rows (reader-paired functions of the file) are mixed in.
import collections, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W          # noqa: E402
import packet               # noqa: E402
import win_confirm as C     # noqa: E402
import win_classsheet as S  # noqa: E402

DIR = os.path.join(W.N, 'filesheet')
SEEN = os.path.join(W.N, 'filesheet-seen.tsv')
ROWS = int(os.environ.get('FILE_ROWS', '30'))
HEAD = int(os.environ.get('FILE_LINES', '8'))

def world():
    led = C.ledger()
    port_of = {}
    for f, line, name, win in W.port_defs():
        if win:
            port_of[W.a8(win)] = '%s:%d %s' % (f, line, name)
    for a, c in led.items():
        if c[4] == 'wired' and c[5]:
            port_of[a] = c[5]
    callers, callees = W.calls()
    seen = {c[0] for c in W.rows(SEEN, skip=0)} if os.path.exists(SEEN) else set()
    by_file = collections.defaultdict(set)
    for a, c in led.items():
        if c[4] != 'open' or a in seen:
            continue
        files = collections.Counter()
        for x in callers.get(a, ()):
            if x in port_of:
                files[port_of[x].split(':')[0]] += 2
        for x in callees.get(a, ()):
            if x in port_of:
                files[port_of[x].split(':')[0]] += 1
        if files:
            by_file[files.most_common(1)[0][0]].add(a)
    return led, port_of, by_file, seen

def listing():
    led, port_of, by_file, seen = world()
    for f, rows in sorted(by_file.items(), key=lambda t: -len(t[1]))[:int(os.environ.get('FILE_LIST', '40'))]:
        print('%3d  %s' % (len(rows), f.replace('native/src/', '')))

def batch(skip):
    """several small files in one sheet: files in list order until ROWS rows are on it"""
    led, port_of, by_file, seen = world()
    taken = {c[5].split(' ', 1)[0] for c in led.values() if c[5]}
    if os.environ.get('FILE_RAN'):          # only the functions a retail run reached
        ran = {W.a8(c[0]) for c in W.rows(os.path.join(W.N, 'win-cover.tsv'))}
        by_file = {f: {a for a in rows if a in ran} for f, rows in by_file.items()}
        by_file = {f: rows for f, rows in by_file.items() if rows}
    order = sorted(by_file, key=lambda k: (-len(by_file[k]), k))[skip:]
    w = packet.World()
    pops = W.pops()
    out, key, ports_key, n, pn = ['# File sheet (several files). For each row R: a P of its file, a file:line Name, covered / replaced / compiler, or n.', ''], [], [], 0, 0
    for f in order:
        if n >= ROWS:
            break
        stem = f.rsplit('.', 1)[0]
        ports = [('%s:%d' % (pf, line), name) for pf, line, name, win in W.port_defs()
                 if pf.rsplit('.', 1)[0] == stem and not win and '%s:%d' % (pf, line) not in taken]
        ports = [p for p in ports if not (p[0].split(':')[0].endswith('.h') and len(C.port_body(p[0])) == 1)][:int(os.environ.get('FILE_PORTS', '30'))]
        out.append('## %s' % f.replace('native/src/', ''))
        line = []
        for loc, name in ports:
            pn += 1
            ports_key.append('P%03d\t%s %s' % (pn, loc, name))
            line.append('P%03d %s:%s' % (pn, name.split('::')[-1] if name.count('::') == 1 else name, loc.rsplit(':', 1)[1]))
        out.append(' | '.join(line))
        out.append('')
        for a in sorted(by_file[f]):
            n += 1
            rid = 'R%02d' % n
            key.append('%s\t%s\t' % (rid, a))
            cs = sorted(w.S.callers_of.get(a, ()))
            out.append('### %s  (%s bytes%s)' % (rid, w.sizes.get(a, '?'), ', pops %d' % pops[a] if a in pops else ''))
            if cs:
                out.append('called by: ' + ', '.join(w.label(c, {}) for c in cs[:4]) + (' ... %d more' % (len(cs) - 4) if len(cs) > 4 else ''))
            text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
            out.extend(C.cap(text, max(HEAD, 6)))
            out.append('')
    os.makedirs(DIR, exist_ok=True)
    open(os.path.join(DIR, 'sheet.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'sheet.key'), 'w').write('\n'.join(key) + '\n')
    open(os.path.join(DIR, 'ports.key'), 'w').write('\n'.join(ports_key) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    print('%d rows, %d port definitions in re/names/filesheet/sheet.md' % (n, pn))

def nxt(want):
    led, port_of, by_file, seen = world()
    if want:
        f = want if want.startswith('native/src/') else 'native/src/' + want
    else:
        f = max(by_file, key=lambda k: len(by_file[k]))
    rows = sorted(by_file.get(f, ()))[:ROWS]
    if not rows:
        sys.exit('no open rows for ' + f)
    taken = {c[5].split(' ', 1)[0] for c in led.values() if c[5]}
    stem = f.rsplit('.', 1)[0]
    ports = [('%s:%d' % (pf, line), name) for pf, line, name, win in W.port_defs()
             if pf.rsplit('.', 1)[0] == stem and not win and '%s:%d' % (pf, line) not in taken]
    def trivial(loc):                      # one-line header bodies: accessors and empty defaults crowd the list
        b = C.port_body(loc)
        return loc.split(':')[0].endswith('.h') and len(b) == 1 and len(b[0]) < 130 and not os.environ.get('FILE_ALL')
    ports = [p for p in ports if not trivial(p[0])]
    rnd = random.Random(len(seen) * 7919 + len(rows))
    pool = [a for a, c in led.items() if c[7] in C.READERS and c[4] == 'wired' and c[5] and c[5].split(':')[0].rsplit('.', 1)[0] == stem]
    ctl = rnd.sample(pool, min(len(pool), max(2, len(rows) // 6)))
    ports = sorted(set(ports + [tuple(led[a][5].split(' ', 1)) for a in ctl]))
    pid = {loc: 'P%02d' % i for i, (loc, _n) in enumerate(ports, 1)}
    items = [(a, None) for a in rows] + [(a, pid[led[a][5].split(' ', 1)[0]]) for a in ctl]
    rnd.shuffle(items)
    w = packet.World()
    pops = W.pops()
    os.makedirs(DIR, exist_ok=True)
    out = ['# File sheet: %s. For each row R: the port definition P it is, a file:line Name, covered / replaced / compiler, or n.' % f.replace('native/src/', ''),
           '', '## Unpaired definitions of the file', '']
    for loc, name in ports:
        body = C.port_body(loc)
        out.append('%s  :%s  %s' % (pid[loc], loc.rsplit(':', 1)[1], (body[0].strip() if body else name)[:150]))
    out += ['', '## Open Windows functions used from this file', '']
    key = []
    for i, (a, truth) in enumerate(items, 1):
        rid = 'R%02d' % i
        key.append('%s\t%s\t%s' % (rid, a, truth or ''))
        cs = sorted(w.S.callers_of.get(a, ()))
        out.append('### %s  (%s bytes%s)' % (rid, w.sizes.get(a, '?'), ', pops %d' % pops[a] if a in pops else ''))
        if cs:
            out.append('called by: ' + ', '.join(w.label(c, {}) for c in cs[:5]) + (' ... %d more' % (len(cs) - 5) if len(cs) > 5 else ''))
        text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
        out.extend(C.cap(text, max(HEAD, 6)))
        out.append('')
    open(os.path.join(DIR, 'sheet.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'sheet.key'), 'w').write('\n'.join(key) + '\n')
    open(os.path.join(DIR, 'ports.key'), 'w').write('\n'.join('%s\t%s %s' % (pid[loc], loc, name) for loc, name in ports) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    print('%s: %d rows (%d open of %d, %d known), %d port definitions in re/names/filesheet/sheet.md' % (
        f.replace('native/src/', ''), len(items), len(rows), len(by_file.get(f, ())), len(ctl), len(ports)))

if __name__ == '__main__':
    if '--list' in sys.argv:
        listing()
    elif '--next' in sys.argv:
        i = sys.argv.index('--next')
        nxt(sys.argv[i + 1] if len(sys.argv) > i + 1 else None)
    elif '--batch' in sys.argv:
        i = sys.argv.index('--batch')
        batch(int(sys.argv[i + 1]) if len(sys.argv) > i + 1 else 0)
    elif '--take' in sys.argv:
        S.DIR, S.SEEN = DIR, SEEN
        S.take()
    else:
        sys.exit('see the header')
