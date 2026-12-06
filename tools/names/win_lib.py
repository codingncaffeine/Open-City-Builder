#!/usr/bin/env python3
# Phase 6l (s123): standard-library and compiler-made code among the open Windows functions, answered by a trained
# classifier instead of a reader. The packets showed that close to half of the open rows are container, algorithm and
# record-copy code the port takes from the C++ standard library. The ledger holds thousands of labelled examples of
# both kinds, so the difference is learned: a logistic regression over the normalized decompile (1 to 3 token runs;
# every call shown as its locked name or its callee's ledger answer) plus what calls the function (the callers' ledger
# answers), table slot, class hint, strings, virtual calls and size.
# Two models: no-port code (replaced / compiler) against game code (wired / covered / ported), then replaced against
# compiler inside the first group. A row is answered only above the score at which the hold-out is at least PREC
# right, measured on the rows the packet readers labelled (they are a sample of the open population; the rows the
# older passes answered are not). Right means the function has no port function of its own (replaced, compiler or
# covered); wrong means it is wired or ported, the mistake that would hide a pairing.
#   python3 -I tools/names/win_lib.py --eval   5-fold hold-out: precision and yield per score
#   python3 -I tools/names/win_lib.py          writes its answers (tool win_lib.py), then run win_ledger.py; run it
#                                              again afterwards: answered callers and callees change the features
import collections, math, os, random, re, sys, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

TOOL = 'win_lib.py'
D = 1 << 18
PREC = float(os.environ.get('LIB_PREC', '0.985'))
EPOCHS = int(os.environ.get('LIB_EPOCHS', '10'))
NOPORT = ('replaced', 'compiler')
GAME = ('wired', 'covered', 'ported')

led, seen, tool_of, role_of, owner_has = {}, {}, {}, {}, {}
for c in W.rows(W.LEDGER):
    if len(c) >= 5:
        a = W.a8(c[0])
        t = c[7] if len(c) > 7 else ''
        led[a] = 'open' if t == TOOL else c[4]            # its own earlier answers are not training data,
        seen[a] = c[4]                                    # but they do show as what a caller or callee is
        tool_of[a] = t
        role_of[a] = c[3]
        owner_has[a] = bool(c[2])
        led[a + ':bytes'] = c[1]
names = W.names()
callers, callees = W.calls()
strs = W.strings() if hasattr(W, 'strings') else {}

def kind_of(a):
    if a in names: return 'named'
    return seen.get(a, '?')

def callee_tok(a, me):
    if a == me: return 'SELF'
    n = names.get(a)
    if n: return 'N:' + W.plain(n).split('<')[0]
    return 'K:' + seen.get(a, '?')

def toks(a):
    s = '\n'.join(W.decompile(a).split('\n')[2:])
    s = re.sub(r'\b(?:thunk_)?FUN_([0-9a-f]{8})\b', lambda m: ' ' + callee_tok(m.group(1), a) + ' ', s)
    s = re.sub(r'\b[a-z]{1,3}Var\d+\b', 'V', s)
    s = re.sub(r'\bparam_\d+\b', 'P', s)
    s = re.sub(r'\b(?:local|auStack|uStack|iStack|pcStack|puStack|piStack|in_stack|extraout|unaff|in)_[0-9A-Za-z_]+\b', 'L', s)
    s = re.sub(r'\b(?:LAB|code_r0x|joined_r0x|switchD|caseD|DAT|PTR|s)_[0-9a-f_A-Za-z]+\b', 'D', s)
    return re.findall(r'[A-Za-z_:][A-Za-z0-9_:?<>~-]*|0x[0-9a-f]+|\d+|[^\s\w]', s)

def bucket(n, edges):
    for e in edges:
        if n <= e: return str(e)
    return 'more'

def features(a):
    tk = toks(a)
    f = collections.Counter()
    for n in (1, 2, 3):
        for i in range(len(tk) - n + 1):
            f[' '.join(tk[i:i + n])] += 1
    raw = W.decompile(a)
    cs = [kind_of(x) for x in callers.get(a, ())]
    f['S:callers=' + bucket(len(cs), (0, 1, 2, 4, 8))] = 3
    for k, n in collections.Counter(cs).items():
        f['S:caller:' + k] = 2 + n
    if cs:
        np_ = sum(k in NOPORT for k in cs) / len(cs)
        f['S:callers-noport=' + bucket(int(np_ * 4), (0, 1, 2, 3))] = 3
        f['S:callers-named=' + bucket(int(4 * sum(k in ('named',) + GAME for k in cs) / len(cs)), (0, 1, 2, 3))] = 3
    f['S:vcalls=' + bucket(raw.count('(**(code **)'), (0, 1, 3))] = 3
    f['S:slot=' + str('slot ' in role_of.get(a, ''))] = 3
    f['S:owner=' + str(owner_has.get(a, False))] = 2
    f['S:string=' + str(bool(strs.get(a)) if isinstance(strs, dict) else False)] = 2
    f['S:this=' + str('__thiscall' in raw or '__fastcall' in raw)] = 2
    b = led.get(a + ':bytes', '0')
    f['S:size=' + bucket(int(b) if b.isdigit() else 0, (16, 32, 64, 128, 256, 512))] = 2
    idx = collections.defaultdict(float)
    for t, c in f.items():
        idx[zlib.crc32(t.encode()) % D] += 1.0 + math.log(c)
    i = np.fromiter(idx.keys(), dtype=np.int64, count=len(idx))
    v = np.fromiter(idx.values(), dtype=np.float64, count=len(idx))
    return i, v / (np.linalg.norm(v) or 1.0)

def train(samples, epochs=EPOCHS, seed=3):
    """samples: list of (idx, val, y). Logistic regression, AdaGrad."""
    w, g2, b, bg2 = np.zeros(D), np.full(D, 1e-8), 0.0, 1e-8
    order = list(range(len(samples)))
    rnd = random.Random(seed)
    for _ in range(epochs):
        rnd.shuffle(order)
        for k in order:
            i, v, y = samples[k]
            z = float(w[i] @ v) + b
            p = 1.0 / (1.0 + math.exp(-max(-30.0, min(30.0, z))))
            g = (p - y) * v + 1e-6 * w[i]
            g2[i] += g * g
            w[i] -= 0.5 * g / np.sqrt(g2[i])
            bg2 += (p - y) ** 2
            b -= 0.5 * (p - y) / math.sqrt(bg2)
    return w, b

def score(m, i, v):
    return float(m[0][i] @ v) + m[1]

lab = [a for a, k in led.items() if ':' not in a and (k in NOPORT or k in GAME)]
opn = [a for a, k in led.items() if ':' not in a and k == 'open']
FV = {a: features(a) for a in lab + opn}
y1 = {a: 1.0 if led[a] in NOPORT else 0.0 for a in lab}

def threshold(pairs):
    """lowest score with precision >= PREC over everything above it; pairs = (score, right)"""
    pairs = sorted(pairs, reverse=True)
    best, ok = None, 0
    for n, (s, r) in enumerate(pairs, 1):
        ok += r
        if n >= 50 and ok / n >= PREC:
            best = (s, n, ok)
    return best

def holdout():
    keys = sorted(lab)
    random.Random(7).shuffle(keys)
    sc = {}
    for f in range(5):
        fo = set(keys[f::5])
        m = train([(FV[a][0], FV[a][1], y1[a]) for a in keys if a not in fo])
        for a in fo:
            sc[a] = score(m, *FV[a])
    return sc

sc = holdout()
reader = [a for a in lab if tool_of.get(a, '') in ('win_packet.py', 'win_hand.py')]
OWN = ('wired', 'ported')       # a wrong answer that matters: the function has a port function of its own
th_all = threshold([(sc[a], led[a] not in OWN) for a in lab])
th_rd = threshold([(sc[a], led[a] not in OWN) for a in reader])
print('labelled %d (no-port %d, game %d), reader-labelled %d, open %d' % (
    len(lab), sum(y1.values()), len(lab) - sum(y1.values()), len(reader), len(opn)))
print('hold-out, all labelled rows: score >= %.2f takes %d, %d right' % th_all if th_all else 'hold-out all: bar not met')
print('hold-out, reader-labelled rows: score >= %.2f takes %d, %d right' % th_rd if th_rd else 'hold-out reader: bar not met')
if '--eval' in sys.argv:
    for t in (1.0, 1.5, 2.0, 2.5, 3.0, 4.0):
        for nm, rows_ in (('all', lab), ('reader', reader)):
            got = [a for a in rows_ if sc[a] >= t]
            pos = sum(y1[a] for a in rows_)
            if got:
                print('  score >= %.1f  %-6s takes %5d  no-port %.2f%%  without an own port function %.2f%%  of the no-port rows %.0f%%' % (
                    t, nm, len(got), 100.0 * sum(y1[a] for a in got) / len(got),
                    100.0 * sum(led[a] not in OWN for a in got) / len(got), 100.0 * sum(y1[a] for a in got) / max(1, pos)))
    sys.exit(0)
if not th_rd:
    sys.exit('the bar is not met on the reader-labelled rows: nothing written')
TH = max(th_rd[0], th_all[0] if th_all else th_rd[0])
# the bar per number of callers: a function with one caller is far more often a container or copy helper than one
# with many, so its bar sits lower. Each stratum is held to the same PREC on its own reader-labelled hold-out rows.
def stratum(a):
    n = len(callers.get(a, ()))
    return '0' if n == 0 else '1' if n == 1 else '2-3' if n <= 3 else '4+'
TH_S = {}
for st in ('0', '1', '2-3', '4+'):
    t = threshold([(sc[a], led[a] not in OWN) for a in reader if stratum(a) == st])
    if t and t[0] < TH:
        TH_S[st] = t
        print('  callers %-3s: score >= %.2f takes %d hold-out rows, %d right' % (st, t[0], t[1], t[2]))
m1 = train([(FV[a][0], FV[a][1], y1[a]) for a in lab])
pos = [a for a in lab if y1[a] == 1.0]
m2 = train([(FV[a][0], FV[a][1], 1.0 if led[a] == 'replaced' else 0.0) for a in pos])
out = []
for a in opn:
    s = score(m1, *FV[a])
    t = TH_S.get(stratum(a))
    bar, ok, n = (t[0], t[2], t[1]) if t else (TH, th_rd[2], th_rd[1])
    if s >= bar:
        k = 'replaced' if score(m2, *FV[a]) >= 0.0 else 'compiler'
        out.append(dict(address=a, answer=k, evidence='library / compiler classifier, score %.2f (bar %.2f for %s callers: hold-out %d of %d right on reader-labelled rows)' % (
            s, bar, stratum(a), ok, n)))
with open(os.path.join(W.N, 'win-lib-scores.tsv'), 'w') as f:        # for the packet sheets: how library-like a row is
    f.write('address\tscore\n')
    for a in lab + opn:
        f.write('%s\t%.2f\n' % (a, score(m1, *FV[a])))
have = {o['address'] for o in out}
kept = [r for r in W.load_answers() if r['tool'] == TOOL and r['address'] not in have]   # earlier rounds stay
W.write_answers(TOOL, out + kept)
print('%d answers at score >= %.2f (%d new this round, %d kept from earlier rounds)' % (
    len(out) + len(kept), TH, len(out), len(kept)), dict(collections.Counter(r['answer'] for r in out + kept)))
