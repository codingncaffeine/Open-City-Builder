#!/usr/bin/env python3
# Phase 6l (s123): the confirm queue. Reading packets in address order asks "what is this function", and half the
# rows come back unclear because the port side was never on the page. This asks a narrower question about the rows
# where the learned pairing (win_pair.py) has a strong candidate: "is this Windows function that port definition",
# with both bodies side by side, best score first.
#   python3 -I tools/names/win_confirm.py --next 24     writes re/names/confirm/batch.md (rows C01.., no addresses)
#   python3 -I tools/names/win_confirm.py --take        reads re/names/confirm/verdicts.tsv: Cnn <TAB> y|n <TAB> evidence
# A row that is not the candidate but is plain from its own body may be answered in place of n with covered,
# replaced or compiler and the evidence (an inlined member constructor, a typed setter the port folds into one
# template, a static-instance accessor); it becomes that answer in win-hand.tsv with no port function.
# Known rows are mixed in (a reader-paired function shown with the ranker's best candidate, which is its real
# definition or not); --take scores the answers on them and refuses the batch under 90%. A yes becomes a wired row of
# re/names/win-hand.tsv; a no is remembered and not asked again. Then win_hand.py and win_ledger.py.
import datetime, os, random, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W      # noqa: E402
import packet           # noqa: E402

DIR = os.path.join(W.N, 'confirm')
SEEN = os.path.join(W.N, 'confirm-seen.tsv')
FLOOR = float(os.environ.get('CONFIRM_FLOOR', '1.0'))
HEAD = int(os.environ.get('CONFIRM_LINES', '24'))
READERS = ('win_packet.py', 'win_hand.py')
OTHER = ('covered', 'replaced', 'compiler')

def ledger():
    out = {}
    for c in W.rows(W.LEDGER):
        if len(c) >= 5:
            out[W.a8(c[0])] = c + [''] * (8 - len(c))
    return out

def port_body(loc):
    f, ln = loc.rsplit(':', 1)
    try:
        lines = open(os.path.join(W.ROOT, f), errors='replace').read().split('\n')
    except OSError:
        return []
    depth, seen, out = 0, False, []
    for i in range(int(ln) - 1, min(len(lines), int(ln) + 300)):
        code = re.sub(r'//.*', '', lines[i])
        if lines[i].strip() and not lines[i].strip().startswith('//'):
            out.append(re.sub(r'\s+//.*$', '', lines[i].rstrip())[:170])
        depth += code.count('{') - code.count('}')
        seen = seen or '{' in code
        if (seen and depth <= 0) or (not seen and ';' in code):
            break
    return out

def cap(lines, n):
    return lines if len(lines) <= n + 3 else lines[:n - 5] + ['  ... %d lines ...' % (len(lines) - n)] + lines[-5:]

def hopeless(a, cand):
    """Pairs that cannot be right by their kind, so they are not shown: a body that stores a class table against a
    candidate that is neither constructor nor destructor (or the other of the two), and a Release / AddRef candidate
    for a body that counts nothing."""
    name = cand.split(' ', 1)[1] if ' ' in cand else cand
    parts = name.split('::')
    ctor = len(parts) >= 2 and parts[-1] == parts[-2]
    dtor = parts[-1].startswith('~')
    text = W.decompile(a)
    lines = [l.strip() for l in text.split('\n')]
    sig = next((l for l in lines if 'FUN_' in l and '(' in l and not l.startswith('/*')), '')
    body = [l for l in lines[lines.index('{') + 1:] if l and not re.match(r'^[A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)] if '{' in lines else []
    stores = bool(body) and bool(re.match(r'(\*param_1|param_1\[\d+\]) = &PTR_', body[0]))
    if stores:
        if not (ctor or dtor):
            return True
        returns_this = sig.startswith('undefined4 *') or sig.startswith('int *')
        if (ctor and not returns_this and 'param_2' not in sig) or (dtor and returns_this and 'byte param_2' not in sig):
            return True
    if parts[-1] in ('Release', 'AddRef') and not re.search(r'\+ -1|- 1|\+ 1', text):
        return True
    return False

def nxt(n):
    led = ledger()
    seen = {c[0] for c in W.rows(SEEN, skip=0)} if os.path.exists(SEEN) else set()
    rows = []
    ran = {W.a8(c[0]) for c in W.rows(os.path.join(W.N, 'win-cover.tsv'))}
    for c in W.rows(os.path.join(W.N, 'win-pair.tsv')):
        if len(c) >= 3 and led.get(c[0], [''] * 5)[4] == 'open' and c[0] not in seen and float(c[2]) >= FLOOR:
            lead = float(c[2]) - (float(c[4]) if len(c) > 4 else -9)
            rows.append((float(c[2]) + min(lead, 2.0) + (3.0 if c[0] in ran else 0.0), c[0], c[1]))   # retail-run rows first
    rows.sort(reverse=True)
    best, one = set(), []
    for r in rows:              # a port definition is asked about once per batch, for its best-scoring row
        if len(one) >= n:
            break
        if r[2] not in best and not hopeless(r[1], r[2]):
            best.add(r[2])
            one.append(r)
    real = one[:n]
    rnd = random.Random(len(seen) * 7919 + len(real))
    pool = [a for a, c in led.items() if c[7] in READERS and c[4] == 'wired' and c[5]]
    ctl = rnd.sample(pool, max(3, n // 5))
    r = subprocess.run([sys.executable, '-I', os.path.join(W.ROOT, 'tools', 'names', 'win_pair.py'), '--cands'] + ctl,
                       capture_output=True, text=True)
    items = [(a, loc, None) for _, a, loc in real]
    for ln in r.stdout.split('\n'):
        c = ln.split('\t')
        if len(c) >= 3:
            truth = led[c[0]][5]
            cand = '%s %s' % (c[1], c[2])
            same = cand.split(' ', 1)[1].rsplit('::', 1)[-1] == truth.split(' ', 1)[1].rsplit('::', 1)[-1] and \
                cand.split(':')[0] == truth.split(':')[0]
            items.append((c[0], cand, 'y' if same else 'n'))
    rnd.shuffle(items)
    w = packet.World()
    try:
        pops = W.pops()
    except Exception:
        pops = {}
    os.makedirs(DIR, exist_ok=True)
    out, key = ['# Confirm batch: is the Windows function the port definition shown under it? (y / n)', ''], []
    for i, (a, cand, truth) in enumerate(items, 1):
        rid = 'C%02d' % i
        key.append('%s\t%s\t%s\t%s' % (rid, a, cand, truth or ''))
        cs = sorted(w.S.callers_of.get(a, ()))
        out.append('### %s  (%s bytes%s%s)' % (rid, w.sizes.get(a, '?'),
                   ', pops %d argument bytes' % pops[a] if a in pops else '',
                   ', class ' + w.S.owner(a) if w.S.owner(a) else ''))
        if cs:
            out.append('called by: ' + ', '.join(w.label(c, {}) for c in cs[:6]) + (' ... %d more' % (len(cs) - 6) if len(cs) > 6 else ''))
        text = [l for l in w.decompile(a, {}) if not re.match(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$', l)]
        out.extend(cap(text, HEAD))
        out.append('PORT ' + cand.replace('native/src/', ''))
        out.extend('    ' + l.strip() for l in cap(port_body(cand.split(' ', 1)[0]), HEAD))
        out.append('')
    open(os.path.join(DIR, 'batch.md'), 'w').write('\n'.join(out) + '\n')
    open(os.path.join(DIR, 'batch.key'), 'w').write('\n'.join(key) + '\n')
    if os.path.exists(os.path.join(DIR, 'verdicts.tsv')):
        os.remove(os.path.join(DIR, 'verdicts.tsv'))
    print('%d rows (%d from the queue of %d, %d known) in re/names/confirm/batch.md' % (len(items), len(real), len(rows), len(items) - len(real)))

def take():
    key = {c[0]: c for c in W.rows(os.path.join(DIR, 'batch.key'), skip=0)}
    ver = {c[0]: c for c in W.rows(os.path.join(DIR, 'verdicts.tsv'), skip=0) if len(c) >= 2}
    missing = [k for k in key if k not in ver]
    if missing:
        sys.exit('no verdict for: ' + ' '.join(missing))
    ok = n = wrong_yes = 0
    for k, c in key.items():
        if len(c) > 3 and c[3]:
            n += 1
            said = 'y' if ver[k][1] == 'y' else 'n'
            ok += said == c[3]
            if said != c[3]:
                print('known row %s: said %s, truth %s (%s)' % (k, ver[k][1], c[3], c[2]))
                wrong_yes += ver[k][1] == 'y'
    print('known rows: %d of %d right, %d wrong yes' % (ok, n, wrong_yes))
    if wrong_yes:           # a wrong yes would write a false pairing; a wrong no only leaves a row open
        sys.exit('a yes on a known wrong pair: nothing taken, read the batch again')
    today = datetime.date.today().isoformat()
    yes = no = other = 0
    for k, v in ver.items():
        if v[1] in OTHER and not (len(v) > 2 and v[2].strip()):
            sys.exit('%s: %s needs its evidence' % (k, v[1]))
        if v[1] not in OTHER and v[1] not in ('y', 'n'):
            sys.exit('%s: the verdict is y, n, %s' % (k, ', '.join(OTHER)))
    with open(os.path.join(W.N, 'win-hand.tsv'), 'a', encoding='utf-8') as hand, open(SEEN, 'a', encoding='utf-8') as seen:
        for k, c in key.items():
            if len(c) > 3 and c[3]:
                continue
            v = ver[k]
            seen.write('%s\t%s\t%s\n' % (c[1], v[1], c[2]))
            if v[1] == 'y':
                ev = v[2].strip() if len(v) > 2 and v[2].strip() else 'bodies read side by side in the confirm queue'
                hand.write('%s\twired\t%s\t%s\t%s\n' % (c[1], c[2], ev, today))
                yes += 1
            elif v[1] in OTHER:
                hand.write('%s\t%s\t\t%s\t%s\n' % (c[1], v[1], v[2].strip(), today))
                other += 1
            else:
                no += 1
    print('taken: %d yes (wired rows added to win-hand.tsv), %d answered otherwise, %d no' % (yes, other, no))

if __name__ == '__main__':
    if '--next' in sys.argv:
        nxt(int(sys.argv[sys.argv.index('--next') + 1]))
    elif '--take' in sys.argv:
        take()
    else:
        sys.exit(__doc__ or 'see the header')
