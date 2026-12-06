#!/usr/bin/env python3
# Phase 6l (s123): a learned pairing of open Windows functions with port definitions no Windows function has yet.
# The older pairing passes scored candidates with hand-set weights. This one learns the weights from the pairs the
# readers confirmed: for a Windows function, the candidates are the free definitions of the port files its address
# neighbours and callers live in, plus the files of its owner class. Each (function, candidate) pair gets measurable
# signs: shared constants and strings, shared callee names, whether the port function of a paired caller calls the
# candidate, class, argument bytes against the parameter list, position between the neighbours' definitions, size.
# A logistic regression turns the signs into a score; a row is answered only when its best candidate clears a score
# and a lead over the second best at which the hold-out on reader-labelled rows is at least PREC right, and when no
# other row claims the same definition with a higher score.
#   python3 -I tools/names/win_pair.py --eval   hold-out only
#   python3 -I tools/names/win_pair.py --cands ADDR...   the three best candidates of any functions (packet sheets)
#   python3 -I tools/names/win_pair.py          writes answers (tool win_pair.py) and re/names/win-pair.tsv, the three
#                                               best candidates of every open row for the packet sheets
import collections, math, os, random, re, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W      # noqa: E402
import winport          # noqa: E402

TOOL = 'win_pair.py'
PREC = float(os.environ.get('PAIR_PREC', '0.97'))
READERS = ('win_packet.py', 'win_hand.py')
S = winport.State(TOOL)
names = W.names()
sizes = W.functions()
strs = W.strings()
callers, callees = W.calls()
try:
    POPS = W.pops()
except Exception:
    POPS = {}

led = {}
for c in W.rows(W.LEDGER):
    if len(c) >= 5:
        c = c + [''] * (8 - len(c))
        led[W.a8(c[0])] = c
for a, n in names.items():                               # named functions are not ledger rows: they get a plain one,
    if a not in led:                                     # so that a packet's known rows can be ranked like any other
        led[a] = [a, str(sizes.get(a, 0)), W.class_of(W.plain(n)) or '', '', 'named', '', '', '']
order = sorted(led)
pos = {a: i for i, a in enumerate(order)}

# ---- port side -----------------------------------------------------------------------------------------------
DEFS = W.port_defs()                                     # (file, line, name, win)
by_file = collections.defaultdict(list)
for f, line, name, win in DEFS:
    by_file[f].append((line, name, win))
for f in by_file:
    by_file[f].sort()
by_class = collections.defaultdict(set)
for f, line, name, win in DEFS:
    if '::' in name:
        by_class[name.rsplit('::', 1)[0].split('::')[-1]].add(f)
_lines = {}

def flines(f):
    if f not in _lines:
        try:
            _lines[f] = open(os.path.join(W.ROOT, f), encoding='utf-8', errors='replace').read().split('\n')
        except OSError:
            _lines[f] = []
    return _lines[f]

def body_text(f, line):
    ls = flines(f)
    depth, seen, out = 0, False, []
    for i in range(line - 1, min(len(ls), line + 400)):
        code = re.sub(r'"(\\.|[^"\\])*"', lambda m: m.group(0).replace('{', ' ').replace('}', ' ').replace(';', ' '), re.sub(r'//.*', '', ls[i]))
        out.append(ls[i])
        depth += code.count('{') - code.count('}')
        seen = seen or '{' in code
        if (seen and depth <= 0) or (not seen and ';' in code):
            break
    return '\n'.join(out)

NUM = re.compile(r'\b0x[0-9a-fA-F]+\b|\b\d+\.\d+(?:[eE][-+]?\d+)?f?\b|\b\d+\b')

def consts(text):
    out = set()
    for t in NUM.findall(text):
        try:
            if t.lower().startswith('0x'):
                v = int(t, 16)
            elif '.' in t:
                v = float(t.rstrip('f'))
                if v == int(v) and abs(v) < 1e9:
                    v = int(v)
            else:
                v = int(t)
        except ValueError:
            continue
        if isinstance(v, float) or v > 8:
            out.add(v if isinstance(v, float) else v & 0xffffffff)
    return out

class Def:
    __slots__ = ('f', 'line', 'name', 'win', 'consts', 'strs', 'calls', 'nparam', 'wide', 'size', 'cls', 'short', 'nbr', 'ncall', 'nloop', 'void')
    def __init__(self, f, line, name, win):
        self.f, self.line, self.name, self.win = f, line, name, win
        t = body_text(f, line)
        code = re.sub(r'//.*', '', t)
        self.strs = set(re.findall(r'"((?:\\.|[^"\\]){4,})"', code))
        self.consts = consts(re.sub(r'"(\\.|[^"\\])*"', '', code))
        self.calls = set(re.findall(r'\b([A-Za-z_]\w*)\s*\(', code))
        m = re.search(r'\(([^()]*(?:\([^()]*\)[^()]*)*)\)', code)
        args = m.group(1).strip() if m else ''
        self.nparam = 0 if args in ('', 'void') else args.count(',') + 1
        self.wide = len(re.findall(r'\b(?:double|u?int64_t|long long)\b', args))
        self.size = len(code)
        self.nbr = len(re.findall(r'\b(?:if|case|\?)\b|\?', code))
        self.nloop = len(re.findall(r'\b(?:for|while)\b', code))
        self.ncall = max(0, len(re.findall(r'\b[A-Za-z_]\w*\s*\(', code)) - 1)
        self.void = bool(re.match(r'\s*(?:static\s+|inline\s+|virtual\s+)*void\b', code))
        self.cls = name.rsplit('::', 1)[0].split('::')[-1] if '::' in name else ''
        self.short = name.rsplit('::', 1)[-1]

_defs = {}
def D(f, line, name, win=''):
    k = (f, line)
    if k not in _defs:
        _defs[k] = Def(f, line, name, win)
    return _defs[k]

def def_of_port(text):
    """(file, line) of a ledger 'file:line Name' string, snapped to the indexed definition of that name"""
    m = re.match(r'(\S+?):(\d+) (.+)', text or '')
    if not m:
        return None
    f, line, name = m.group(1), int(m.group(2)), m.group(3)
    best = None
    for l, n, w in by_file.get(f, ()):
        if n == name or n.rsplit('::', 1)[-1] == name.rsplit('::', 1)[-1]:
            if best is None or abs(l - line) < abs(best - line):
                best = l
    if best is None:
        for l, n, w in by_file.get(f, ()):
            if abs(l - line) <= 2:
                best = l
    return (f, best) if best is not None else None

TRUTH_MODE = False
claimed = {}                                             # (file, line) -> (windows address, tool)
for a, c in led.items():
    if c[4] in ('wired', 'ported') and c[5]:
        k = def_of_port(c[5])
        if k:
            claimed[k] = (a, c[7])
def port_def_of(a):
    """(file, line) of the port definition a Windows function is known to be"""
    c = led.get(a)
    if c and c[4] in ('wired', 'ported') and c[5]:
        return def_of_port(c[5])
    if c and c[4] == 'covered' and c[5] and c[7] in READERS and TRUTH_MODE:
        return def_of_port(c[5])
    y = S.port_of_win.get(a)
    if y and y in S.loc:
        return (S.loc[y][0], S.loc[y][1])
    return None

# ---- Windows side --------------------------------------------------------------------------------------------
class Win:
    __slots__ = ('a', 'consts', 'strs', 'calls', 'cls', 'pops', 'size', 'ctor', 'files', 'prev', 'next', 'pcallers', 'nbr', 'ncall', 'nloop', 'void')
_wins = {}
def Wn(a):
    if a in _wins:
        return _wins[a]
    w = Win(); w.a = a
    d = '\n'.join(W.decompile(a).split('\n')[2:])
    w.consts = consts(re.sub(r'\b(?:FUN|DAT|PTR|LAB|switchD|caseD|code_r0x|joined_r0x|s)_[0-9a-fA-F_]+\b', '', d))
    w.strs = set(s for s in strs.get(a, []) if len(s) >= 4)
    w.calls = set()
    for _, x in callees.get(a, ()):
        n = names.get(x)
        if n:
            w.calls.add(W.plain(n).split('<')[0].rsplit('::', 1)[-1])
        else:
            k = port_def_of(x)
            if k:
                w.calls.add(D(k[0], k[1], '').short if (k in _defs) else next((n2 for l, n2, _ in by_file.get(k[0], ()) if l == k[1]), '').rsplit('::', 1)[-1])
    c = led[a]
    w.cls = set(x.strip() for x in re.split(r'[|,]', c[2]) if x.strip() and not x.strip().startswith(('table_', 'fn ', '(')))
    w.pops = POPS.get(a)
    w.size = int(c[1]) if c[1].isdigit() else sizes.get(a, 0)
    w.ctor = '= &PTR_' in d
    w.nbr = len(re.findall(r'\b(?:if|case)\b', d))
    w.nloop = len(re.findall(r'\b(?:for|while|do)\b', d))
    w.ncall = len(callees.get(a, ())) + d.count('(**(code **)')
    w.void = d.lstrip().startswith('void')
    files = collections.Counter()
    i = pos[a]
    w.prev = w.next = None
    for step, attr in ((-1, 'prev'), (1, 'next')):
        j, got = i + step, 0
        while 0 <= j < len(order) and got < 8 and abs(j - i) < 60:
            k = port_def_of(order[j])
            if k:
                files[k[0]] += 1.0 / (1 + got)
                if getattr(w, attr) is None:
                    setattr(w, attr, k)
                got += 1
            j += step
    w.pcallers = []
    for x in callers.get(a, ()):
        k = port_def_of(x)
        if k:
            files[k[0]] += 0.3
            w.pcallers.append(k)
    for cl in w.cls:
        for f in by_class.get(cl, ()):
            files[f] += 2.0
    w.files = [f for f, _ in files.most_common(5)]
    _wins[a] = w
    return w

def candidates(a, allow=()):
    """free definitions of the stretch files; `allow` adds definitions readers have since paired (for training)"""
    w = Wn(a)
    out = []
    for f in w.files:
        for line, name, win in by_file.get(f, ()):
            k = (f, line)
            if win:
                continue
            cl = claimed.get(k)
            if cl is None or k in allow or (cl[1] in READERS + (TOOL,) and allow is not None and allow == 'readers'):
                out.append(D(f, line, name, win))
    return out

idf_c = collections.Counter()
def feats(a, d, cands):
    w = Wn(a)
    sc = w.consts & d.consts
    ci = sum(1.0 / math.log(2 + idf_c[v]) for v in sc)
    cu = len(w.consts | d.consts) or 1
    st = 1.0 if any(s in t or t in s for s in w.strs for t in d.strs) else 0.0
    cc = w.calls & d.calls
    cau = len(w.calls) or 1
    by_caller = 0
    for k in w.pcallers[:6]:
        if k in _defs or True:
            cd = D(k[0], k[1], '')
            if d.short in cd.calls:
                by_caller += 1
    cls = 1.0 if d.cls and d.cls in w.cls else (-1.0 if w.cls and d.cls else 0.0)
    if w.pops is None:
        arg = 0.0
    else:
        need = 4 * d.nparam
        arg = 1.0 if w.pops in (need, need + 4 * d.wide) or (w.pops == 0 and d.nparam <= 1) else -1.0
    between = 0.0; near = 0.0
    if w.prev and w.prev[0] == d.f and w.next and w.next[0] == d.f:
        lo, hi = sorted((w.prev[1], w.next[1]))
        between = 1.0 if lo < d.line < hi else -0.5
    dist = min([abs(d.line - k[1]) for k in (w.prev, w.next) if k and k[0] == d.f] or [5000])
    near = 1.0 / (1.0 + dist / 40.0)
    sr = abs(math.log((w.size + 8.0) / (d.size / 6.0 + 8.0)))
    ctor = 1.0 if (w.ctor and d.cls and d.short.lstrip('~') == d.cls) else 0.0
    return [min(ci, 6.0), len(sc) / cu, st, min(len(cc), 5), len(cc) / cau, min(by_caller, 2), cls, arg, between, near,
            min(sr, 4.0), ctor, math.log(1 + len(cands)), 1.0 if d.size < 90 else 0.0, math.log(8 + w.size),
            abs(math.log((1.0 + w.nbr) / (1.0 + d.nbr))), abs(math.log((1.0 + w.ncall) / (1.0 + d.ncall))),
            abs(math.log((1.0 + w.nloop) / (1.0 + d.nloop))), 1.0 if w.void == d.void else -1.0,
            min(ci, 6.0) * (1.0 if cls > 0 else 0.3), between * near, 1.0]

def train(X, y, epochs=400, lr=0.3):
    X = np.asarray(X, float); y = np.asarray(y, float)
    mu, sd = X.mean(0), X.std(0) + 1e-9
    mu[-1], sd[-1] = 0.0, 1.0
    Z = (X - mu) / sd
    w = np.zeros(X.shape[1])
    wt = np.where(y == 1, (len(y) - y.sum()) / max(1.0, y.sum()), 1.0) ** 0.5
    for _ in range(epochs):
        p = 1 / (1 + np.exp(-np.clip(Z @ w, -30, 30)))
        w -= lr * ((Z * ((p - y) * wt)[:, None]).mean(0) + 1e-4 * w)
    return w, mu, sd

def rank(model, a, cands):
    if not cands:
        return []
    w, mu, sd = model
    X = (np.asarray([feats(a, d, cands) for d in cands], float) - mu) / sd
    s = X @ w
    return sorted(zip(s.tolist(), cands), key=lambda t: -t[0])

def rows_for(a, truth):
    cands = candidates(a, allow={truth} if truth else ())
    return cands

# constants document frequency over the port definitions (rare constants count for more)
for f, line, name, win in DEFS:
    if not win:
        for v in D(f, line, name, win).consts:
            idf_c[v] += 1

LIB = {}                                                 # how library-like win_lib.py scores a function
_sp = os.path.join(W.N, 'win-lib-scores.tsv')
if os.path.exists(_sp):
    for ln in open(_sp).read().split('\n')[1:]:
        if '\t' in ln:
            LIB[ln.split('\t')[0]] = float(ln.split('\t')[1])
labelled = [a for a, c in led.items() if c[7] in READERS and c[4] not in ('open', 'named')]
TRUTH_MODE = True          # a covered row names the definition that carries it: picking that one is right too
truth = {a: (port_def_of(a) if led[a][4] in ('wired', 'ported', 'covered') else None) for a in labelled}
TRUTH_MODE = False
opn = [a for a, c in led.items() if c[4] == 'open']

def make_xy(rows):
    X, y = [], []
    for a in rows:
        t = truth[a]
        if not t:
            continue
        cands = rows_for(a, t)
        if not any((d.f, d.line) == t for d in cands):
            continue
        for d in cands:
            X.append(feats(a, d, cands)); y.append(1.0 if (d.f, d.line) == t else 0.0)
    return X, y

def decide(model, a, t=None):
    r = rank(model, a, rows_for(a, t))
    if not r:
        return None
    return r[0][0], (r[0][0] - r[1][0]) if len(r) > 1 else 9.0, r

if '--cands' in sys.argv:
    model = train(*make_xy(labelled))
    for a in sys.argv[sys.argv.index('--cands') + 1:]:
        a = W.a8(a)
        if a not in led:
            continue
        own = port_def_of(a) if led[a][4] != 'open' else None      # a known row keeps its own definition in the pool
        r = rank(model, a, rows_for(a, own))[:3]
        print(a + ''.join('\t%s:%d\t%s\t%.2f' % (d.f, d.line, d.name, sc_) for sc_, d in r))
    sys.exit(0)
keys = sorted(labelled)
random.Random(11).shuffle(keys)
res = []                                                 # (score, lead, right)
for fo in range(5):
    test = set(keys[fo::5])
    m = train(*make_xy([a for a in keys if a not in test]))
    for a in test:
        dcs = decide(m, a, truth[a])
        if dcs:
            s, lead, r = dcs
            res.append((s, lead, truth[a] is not None and (r[0][1].f, r[0][1].line) == truth[a], LIB.get(a, 0.0), led[a][4],
                        truth[a] is not None and any((d.f, d.line) == truth[a] for _, d in r[:3])))
best = None
for ts in np.arange(-1.0, 8.0, 0.25):
    for tl in (0.0, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0):
        for tb in (-4.0, -3.0, -2.0, -1.0, 0.0, 99.0):
            got = [r_[2] for r_ in res if r_[0] >= ts and r_[1] >= tl and r_[3] <= tb]
            if len(got) >= 40 and sum(got) / len(got) >= PREC and (best is None or len(got) > best[2]):
                best = (float(ts), tl, len(got), sum(got), tb)
nw = sum(1 for a in labelled if truth[a])
print('reader-labelled %d (wired with an indexed definition %d), open %d' % (len(labelled), nw, len(opn)))
top1 = sum(r_[2] for r_ in res)
print('hold-out: best candidate is the reader\'s definition for %d of %d rows with one, in the best three for %d' % (
    top1, nw, sum(r_[5] for r_ in res)))
if best:
    print('hold-out bar %.0f%%: score >= %.2f, lead >= %.1f, library score <= %.1f takes %d rows, %d right (%.1f%% of the wired rows)' % (
        100 * PREC, best[0], best[1], best[4], best[2], best[3], 100.0 * best[3] / max(1, nw)))
else:
    print('hold-out: the bar of %.0f%% is not met at any score' % (100 * PREC))
if '--eval' in sys.argv:
    for ts in (1.0, 2.0, 3.0, 4.0, 5.0):
        for tb in (99.0, -1.0, -3.0):
            got = [r_ for r_ in res if r_[0] >= ts and r_[1] >= 1.0 and r_[3] <= tb]
            if got:
                bad = collections.Counter(r_[4] for r_ in got if not r_[2])
                print('  score >= %.1f, lead >= 1.0, library <= %5.1f: takes %4d, right %.1f%%, wrong by truth %s' % (
                    ts, tb, len(got), 100.0 * sum(r_[2] for r_ in got) / len(got), dict(bad)))
    sys.exit(0)

model = train(*make_xy(labelled))
picks, table = {}, []
for a in opn:
    dcs = decide(model, a)
    if not dcs:
        continue
    s, lead, r = dcs
    table.append((a, r[:3]))
    if best and s >= best[0] and lead >= best[1] and LIB.get(a, 0.0) <= best[4]:
        d = r[0][1]
        k = (d.f, d.line)
        if k not in picks or picks[k][0] < s:
            picks[k] = (s, lead, a, d)
out = []
for k, (s, lead, a, d) in picks.items():
    out.append(dict(address=a, answer='wired', port='%s:%d %s' % (d.f, d.line, d.name),
                    evidence='learned pairing, score %.2f, lead %.1f over the next candidate (bar: %d of %d right on reader-labelled hold-out rows)' % (
                        s, lead, best[3], best[2])))
W.write_answers(TOOL, out)
with open(os.path.join(W.N, 'win-pair.tsv'), 'w', encoding='utf-8') as f:
    f.write('windows\tcandidate 1\tscore 1\tcandidate 2\tscore 2\tcandidate 3\tscore 3\n')
    for a, r in table:
        f.write(a + ''.join('\t%s:%d %s\t%.2f' % (d.f, d.line, d.name, s) for s, d in r) + '\n')
print('%d answers; candidates of %d open rows in re/names/win-pair.tsv' % (len(out), len(table)))
