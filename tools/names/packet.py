#!/usr/bin/env python3
# Phase 6l, reading in bulk: the open Windows (GOG 1.1.641) functions cut into packets a reader takes whole, and the
# check every packet's verdicts pass before one of them reaches the ledger.
# A packet is a stretch of the exe in address order (MSVC emits a source file as one block, so a stretch is one or two
# source files): each open function's decompile with every known function called by its name, its callers and callees,
# the stretch's functions in order, and the port files the stretch's paired functions live in with their definitions
# no Windows function has yet. Rows carry a row number, never an address.
# Hidden among the rows are controls: functions the map or a hand verdict already answers, shown as open. A reader
# cannot tell them apart; the share it gets right is the packet's score, and a packet under the bar is thrown away.
#   python3 -I tools/names/packet.py --build [ROWS=40]   re/names/packets/Pnnn/packet.md, keys in re/names/packet-keys
#   python3 -I tools/names/packet.py --rebuild Pnnn [...] single packets again (a stretch with few known functions takes
#                                                         its controls from the nearest ones outside it)
#   python3 -I tools/names/packet.py --check Pnnn [...]   reads Pnnn/verdicts.tsv: format, controls, evidence
#   python3 -I tools/names/packet.py --ingest             accepted rows of every checked packet -> the ledger's answers
#                                                         (tool win_packet.py), missing / unclear rows -> packet-left.tsv,
#                                                         rows whose evidence says DIFFERS: -> packet-differs.tsv
#   python3 -I tools/names/packet.py --next [N]           the next N packets to hand to readers (marks them started)
#   python3 -I tools/names/packet.py --turn [N]           scores the packets read since the last turn, then names the
#                                                         packets that bring the readers back up to N
#   python3 -I tools/names/packet.py --status             packets built / read / accepted
# The reader's instructions: tools/names/packet-brief.md.
# Verdict rows (verdicts.tsv, tab separated): row, answer, port function ("file:line Name" or empty), confidence
# (high / medium / low), evidence. Answers: wired, covered, replaced, compiler, not-needed, missing, unclear.
# Accepted: the packet's answered controls reach BAR (an `unclear` control is not a miss), and the row is `high` or
# `medium` (PACKET_MEDIUM=0: `medium` only with evidence the check finds itself: a paired callee both call, a rare value
# both hold). --ingest prints how the controls did per confidence over all packets: that is what the choice rests on.
# wired needs a definition no other function has and the same argument bytes; a definition the index does not hold
# (= default, a method written inside its class) becomes `covered` at that line; two rows that claim one definition
# are both set aside. Windows data and the port's source only.
import collections
import os
import random
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402
import winport  # noqa: E402

PK = os.path.join(W.N, 'packets')
KEYS = os.path.join(W.N, 'packet-keys')
LEFT = os.path.join(W.N, 'packet-left.tsv')
TOOL = 'win_packet.py'
BAR = float(os.environ.get('PACKET_BAR', '0.8'))
MEDIUM = os.environ.get('PACKET_MEDIUM', '1') == '1'     # take `medium` rows too (the controls' medium rows are tracked in --ingest)
MAXLINES = int(os.environ.get('PACKET_FN_LINES', '140'))
BUDGET = int(os.environ.get('PACKET_LINES', '1700'))
READER_ANSWERS = ('wired', 'covered', 'replaced', 'compiler', 'not-needed', 'missing', 'unclear')


def hand_rows():
    out = {}
    p = os.path.join(W.N, 'win-hand.tsv')
    if os.path.exists(p):
        for c in W.rows(p, skip=0):
            if len(c) >= 4:
                out[W.a8(c[0])] = c
    return out


class World:
    def __init__(self, tool='packet'):
        # checking and ingesting look at the ledger without this tool's own answers (a row's own answer must not
        # make its definition look taken); building looks at the ledger as it is
        self.S = S = winport.State(tool)
        self.named = W.names()
        self.sizes = W.functions()
        self.strs = W.strings()
        self.order = sorted(self.sizes)
        self.hand = hand_rows()
        taken = set(S.port_of_win.values())
        self.free = lambda y: y in S.loc and not S.win_of_port.get(y) and y not in taken
        self.by_file = collections.defaultdict(list)
        for f, line, name, win in W.port_defs():
            self.by_file[f].append((line, name, win))

    def control_truth(self, a):
        """(answer, port def) when `a` can serve as a control, else None"""
        S = self.S
        if a in self.hand and self.hand[a][1] in ('wired', 'covered') and self.hand[a][2]:
            return self.hand[a][1], self.hand[a][2]
        y = S.port_of_win.get(a)
        if a in self.named and y and S.def_count[y] == 1 and S.port_candidate(y) and self.sizes.get(a, 0) >= 30 \
                and len(S.win_of_port.get(y, ())) == 1:
            return 'wired', S.defs[y]
        c = S.ledger.get(a)
        if c and c[4] == 'replaced' and len(c) > 7 and c[7] in ('win_twins.py', 'win_hand.py') and self.sizes.get(a, 0) >= 30:
            return 'replaced', ''
        return None

    def label(self, a, rowid, own=None):
        """how a function is shown inside a packet"""
        S = self.S
        if a == own:
            return 'THIS'
        if a in rowid:
            return rowid[a]
        folded = '{shared stub}' if a in self.named and self.sizes.get(a, 99) <= 24 and len(S.callers_of.get(a, ())) > 25 else ''
        y = S.port_of_win.get(a)
        if y:
            return y + folded
        if a in self.named:
            return (W.plain(self.named[a]) or 'named_' + a) + (folded or '{no port function}')
        c = S.ledger.get(a)
        if c and c[4] == 'open':
            return 'open_' + a
        if c:
            return '%s_%s' % (c[4].replace('-', ''), a)
        return 'FUN_' + a

    def decompile(self, a, rowid):
        text = W.decompile(a).split('\n')[2:]
        text = [l for l in text if l.strip()]
        labs = {}

        def lab(m):
            return 'LAB_%d' % labs.setdefault(m.group(0), len(labs) + 1)

        def fun(m):
            return self.label(W.a8(m.group(1)), rowid, a).replace('{no port function}', '').replace('{shared stub}', '')
        out = []
        for l in text:
            l = re.sub(r'\b(?:thunk_)?FUN_([0-9a-f]{8})\b', fun, l)
            l = re.sub(r'\b(?:LAB|code_r0x|joined_r0x)_?[0-9a-f]{8}\b', lab, l)
            l = re.sub(r'\b(switchD|caseD)_[0-9a-f]{6,8}\b', r'\1', l)
            out.append(l)
        if len(out) > MAXLINES:
            head = MAXLINES - 30
            out = out[:head] + ['  ... %d lines cut ...' % (len(out) - MAXLINES)] + out[-30:]
        return out


def plan(w, rows_per):
    """packets of open functions in address order, cut by count and by decompile lines"""
    S = w.S
    opens = [a for a in w.order if S.is_open(a)]
    packets, cur, lines = [], [], 0
    for a in opens:
        n = min(MAXLINES, max(4, W.decompile(a).count('\n') - 3))
        gap = cur and int(a, 16) - int(cur[-1], 16) > 0x8000
        if cur and (len(cur) >= rows_per or lines + n > BUDGET or gap and len(cur) >= rows_per // 2):
            packets.append(cur)
            cur, lines = [], 0
        cur.append(a)
        lines += n
    if cur:
        packets.append(cur)
    return packets


def make_packet(w, pid, addrs, index):
    S = w.S
    rnd = random.Random(pid)
    lo, hi = int(addrs[0], 16), int(addrs[-1], 16)
    pad = 0x600
    span = [a for a in w.order if lo - pad <= int(a, 16) <= hi + pad]
    pool = [a for a in span if a not in addrs and w.control_truth(a) and lo - 0x200 <= int(a, 16) <= hi + 0x200]
    # readers that are agents get at least 4 controls and 2 library ones a packet; the main session, whose reading
    # has been scored over many packets, sets PACKET_MIN_CONTROLS=2 PACKET_LIB_CONTROLS=1
    minc, libn = int(os.environ.get('PACKET_MIN_CONTROLS', '4')), int(os.environ.get('PACKET_LIB_CONTROLS', '2'))
    want = max(minc, round(len(addrs) * (0.15 if minc >= 4 else 0.08)))
    truth = {a: w.control_truth(a) for a in pool}
    handc = [a for a in pool if a in w.hand and truth[a][0] != 'replaced']
    rnd.shuffle(handc)
    libc = [a for a in pool if truth[a][0] == 'replaced']
    rnd.shuffle(libc)
    rest = [a for a in pool if a not in w.hand and truth[a][0] != 'replaced']
    rnd.shuffle(rest)
    controls = (handc[:want // 2] + rest)[:want] + libc[:libn]
    if len(controls) < min(5, minc + libn):       # a stretch with hardly a known function: the nearest ones outside it, by distance
        mid = (lo + hi) // 2
        far = [a for a in w.order if a not in addrs and a not in controls and abs(int(a, 16) - mid) < 0x18000
               and (w.control_truth(a) or ('', ''))[0] in ('wired', 'covered')]
        far.sort(key=lambda a: min(abs(int(a, 16) - lo), abs(int(a, 16) - hi)))
        for a in far[:max(0, min(6, minc + libn) - len(controls))]:
            truth[a] = w.control_truth(a)
            controls.append(a)
        span = [a for a in w.order if min(lo - pad, min(int(c, 16) for c in controls) if controls else lo) <= int(a, 16)
                <= max(hi + pad, max(int(c, 16) for c in controls) if controls else hi)]
    truth = {a: truth[a] for a in controls}
    hidden_defs = {t[1].split(' ', 1)[1] for t in truth.values() if t[0] == 'wired'}
    rows = sorted(addrs + controls)
    rowid = {a: 'R%02d' % (k + 1) for k, a in enumerate(rows)}
    out = ['# Packet %s: %d functions of the Windows game to identify' % (pid, len(rows)), '']
    # the stretch in order
    out += ['## The stretch, in address order (the original source order of these files)', '']
    run = []

    def flush():
        if len(run) > 6:
            out.extend(run[:3] + ['    ... %d more known functions ...' % (len(run) - 5)] + run[-2:])
        else:
            out.extend(run)
        run.clear()
    files = collections.Counter()
    for a in span:
        if a in rowid:
            flush()
            out.append('%s    %d bytes' % (rowid[a], w.sizes[a]))
            if a in truth and truth[a][0] == 'wired':
                files[truth[a][1].split(':', 1)[0]] += 1
            continue
        y = S.port_of_win.get(a)
        if y:
            files[S.loc[y][0]] += 1
            run.append('    %s    (%s:%d)' % (y, S.loc[y][0], S.loc[y][1]))
        elif a in w.named:
            run.append('    %s    (no port function)' % (W.plain(w.named[a]) or 'named function'))
        else:
            c = S.ledger.get(a)
            if c and c[4] != 'open':
                run.append('    [%s]' % c[4])
    flush()
    for a in rows:           # files of the rows' paired callers too
        for c in S.callers_of.get(a, ()):
            y = S.port_of_win.get(c)
            if y and c not in rowid:
                files[S.loc[y][0]] += 0.5
    out += ['', '## Port files this stretch lives in', '']
    top = [f for f, n in files.most_common(6) if n >= 1]
    for f in top:
        try:
            total = sum(1 for _ in open(os.path.join(W.ROOT, f), encoding='utf-8', errors='replace'))
        except OSError:
            continue
        fr = [(line, name) for line, name, win in sorted(w.by_file[f])
              if (not win and w.free(name)) or name in hidden_defs]
        out.append('### %s (%d lines; %d known functions of the stretch are here)' % (f, total, int(files[f])))
        out.append('definitions no Windows function has yet (line Name):')
        out.append(', '.join('%d %s' % (line, name) for line, name in fr[:160]) or '(none)')
        out.append('')
    out += ['## The functions', '']
    for a in rows:
        c = S.ledger.get(a) if a not in truth else None
        owner = ''
        if c:
            owner = S.owner(a)
        elif rnd.random() < 0.7 and truth[a][1]:
            owner = W.class_of(truth[a][1].split(' ', 1)[1])
        pops = S.pops.get(a)
        out.append('### %s  (%d bytes%s%s)' % (rowid[a], w.sizes[a],
                                             ', pops %s argument bytes' % pops if pops is not None else '',
                                             ', class ' + owner if owner else ''))
        sl = W.slots().get(a)
        if sl:
            out.append('table slot: ' + ', '.join('slot %d (offset 0x%x) of a class table' % (i, 4 * i) for _, i in sl[:3]))
        cs = sorted(S.callers_of.get(a, ()))
        if cs:
            out.append('called by: ' + ', '.join(w.label(x, rowid) for x in cs[:8]) + (' ... %d more' % (len(cs) - 8) if len(cs) > 8 else ''))
        else:
            out.append('called by: nothing directly (a table slot or a callback)')
        ce = S.wseq.get(a, ())
        if ce:
            out.append('calls, in order: ' + ', '.join(w.label(x, rowid) for x in ce[:16]))
        st = [s for s in w.strs.get(a, []) if len(s) >= 3][:6]
        if st:
            out.append('strings: ' + ' | '.join(repr(s[:80]) for s in st))
        out.append('```c')
        out += w.decompile(a, rowid)
        out += ['```', '']
    d = os.path.join(PK, pid)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'packet.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(out) + '\n')
    with open(os.path.join(KEYS, pid + '.tsv'), 'w', encoding='utf-8') as f:
        f.write('row\taddress\tkind\ttruth answer\ttruth port\n')
        for a in rows:
            t = truth.get(a)
            f.write('%s\t%s\t%s\t%s\t%s\n' % (rowid[a], a, 'control' if t else 'real', t[0] if t else '', t[1] if t else ''))
    paired_callers = sum(1 for a in addrs if any(x in S.port_of_win for x in S.callers_of.get(a, ())))
    index.append((pid, len(addrs), len(controls), len(out), paired_callers, addrs[0], addrs[-1], top[0] if top else ''))


def build(rows_per):
    w = World()
    S = w.S
    os.makedirs(PK, exist_ok=True)
    os.makedirs(KEYS, exist_ok=True)
    done = {d for d in os.listdir(PK) if os.path.exists(os.path.join(PK, d, 'verdicts.tsv'))}
    read = set()
    for d in done:
        for c in W.rows(os.path.join(KEYS, d + '.tsv')):
            read.add(c[1])
    if not os.environ.get('PACKET_APPEND') and any(
            os.path.exists(os.path.join(PK, d, 'reader.started')) or d in done for d in os.listdir(PK)):
        sys.exit('packets are out with readers or read: --rebuild Pnnn for single ones, PACKET_APPEND=1 --build for a new round')
    packets = plan(w, rows_per)
    n0 = 1 + max([int(d[1:]) for d in os.listdir(KEYS) if d[1:5].isdigit()] or [0]) if os.environ.get('PACKET_APPEND') else 1
    made = 0
    index = []
    for i, addrs in enumerate(packets):
        pid = 'P%04d' % (n0 + i)
        if pid in done:
            continue
        addrs = [a for a in addrs if a not in read]
        if not addrs:
            continue
        make_packet(w, pid, addrs, index)
        made += 1
    with open(os.path.join(W.N, 'packet-index.tsv'), 'w', encoding='utf-8') as f:
        f.write('packet\topen rows\tcontrols\tlines\trows with a paired caller\tfirst\tlast\tmain port file\n')
        for r in index:
            f.write('\t'.join(str(x) for x in r) + '\n')
    print('packets: %d built (%d open functions, %d controls) -> %s' % (
        made, sum(r[1] for r in index), sum(r[2] for r in index), PK))


def rebuild(pids):
    """single packets again from their own rows (those still open), never one a reader has"""
    w = World()
    index = {c[0]: c for c in W.rows(os.path.join(W.N, 'packet-index.tsv'))}
    for pid in pids:
        d = os.path.join(PK, pid)
        if os.path.exists(os.path.join(d, 'reader.started')) or os.path.exists(os.path.join(d, 'verdicts.tsv')):
            print('%s: with a reader or read, left alone' % pid)
            continue
        addrs = [c[1] for c in W.rows(os.path.join(KEYS, pid + '.tsv')) if c[2] == 'real' and w.S.is_open(c[1])]
        if not addrs:               # every row was answered since the packet was built: nothing left to read
            index.pop(pid, None)
            if os.path.exists(os.path.join(d, 'packet.md')):
                os.replace(os.path.join(d, 'packet.md'), os.path.join(d, 'packet.answered.md'))
            print('%s: 0 rows, retired' % pid)
            continue
        row = []
        make_packet(w, pid, addrs, row)
        index[pid] = [str(x) for x in row[0]]
        print('%s: %d rows, %d controls' % (pid, row[0][1], row[0][2]))
    with open(os.path.join(W.N, 'packet-index.tsv'), 'w', encoding='utf-8') as f:
        f.write('packet\topen rows\tcontrols\tlines\trows with a paired caller\tfirst\tlast\tmain port file\n')
        for k in sorted(index):
            f.write('\t'.join(index[k]) + '\n')


def same_def(a, b):
    """two "file:line Name" cells name one definition (the line may drift by a few)"""
    if not a or not b or ' ' not in a or ' ' not in b:
        return False
    (la, na), (lb, nb) = a.split(' ', 1), b.split(' ', 1)
    na, nb = na.split('(')[0].strip(), nb.split('(')[0].strip()
    if la.rsplit(':', 1)[0] != lb.rsplit(':', 1)[0]:
        return False
    if na == nb:
        return True
    # the same line with the class left off the name is the same definition
    return la == lb and (na.endswith('::' + nb) or nb.endswith('::' + na))


def read_verdicts(pid):
    path = os.path.join(PK, pid, 'verdicts.tsv')
    key = {c[0]: c for c in W.rows(os.path.join(KEYS, pid + '.tsv'))}
    fixes = os.path.join(W.N, 'packet-control-fixes.tsv')     # address, true port definition, why: a control whose
    if os.path.exists(fixes):                                 # recorded answer was read and found wrong (a map error)
        fx = {W.a8(c[0]): c[1] for c in W.rows(fixes, skip=0) if len(c) > 1}
        for c in key.values():
            if c[1] in fx:
                c.append('fixed')
                if fx[c[1]] == 'skip':                # disputed and not read yet: not scored
                    c[2] = 'skipped control'
                elif fx[c[1]] in W.ANSWER_KINDS:      # the true answer is a kind without a port function
                    c[3], c[4] = fx[c[1]], ''
                else:
                    c[4] = fx[c[1]]
    rows, bad = {}, []
    if not os.path.exists(path):
        return key, rows, ['no verdicts.tsv']
    for n, line in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
        if not line.strip() or line.startswith(('#', 'row\t')):
            continue
        c = [x.strip() for x in line.rstrip('\n').split('\t')]
        c += [''] * (5 - len(c))
        if c[0] not in key:
            bad.append('line %d: unknown row %s' % (n, c[0]))
        elif c[1] not in READER_ANSWERS:
            bad.append('line %d: unknown answer %s' % (n, c[1]))
        elif c[3] not in ('high', 'medium', 'low'):
            bad.append('line %d: confidence is high / medium / low' % n)
        elif c[1] in ('wired', 'covered') and ' ' not in c[2]:
            bad.append('line %d: %s needs "file:line Name"' % (n, c[1]))
        elif c[1] != 'unclear' and len(c[4]) < 15:
            bad.append('line %d: no evidence' % n)
        else:
            rows[c[0]] = c
    return key, rows, bad


def check(pid, w, CT, quiet=False):
    """-> dict(score, tried, accepted rows [(address, answer, port, evidence)], left rows, notes)"""
    S = w.S
    key, rows, bad = read_verdicts(pid)
    defs = {}
    for f, line, name, win in W.port_defs():
        defs.setdefault((f, name), []).append((line, win))
    notes = list(bad)
    right = tried = unclear = falsemiss = 0
    disputes = []
    fixed = {c[1] for c in key.values() if len(c) > 5 and c[5] == 'fixed'}
    conf_right, conf_n = collections.Counter(), collections.Counter()
    for rid, k in key.items():
        if k[2] != 'control':
            continue
        v = rows.get(rid)
        if not v or v[1] == 'unclear':
            unclear += 1
            continue
        if k[3] in ('replaced', 'compiler'):
            if k[3] == 'replaced' and v[1] in ('wired', 'covered') and v[3] != 'low' and k[1] not in fixed:
                # the twin pass called it a library copy and a reader names the port function with evidence: the twin
                # pass has been wrong before (004465a0), so this is listed to read, not scored
                disputes.append((k[1], v[1], v[2], v[4][:300], pid))
                continue
            if v[1] != k[3] and v[1] in ('covered', 'compiler', 'not-needed', 'replaced'):      # another way of saying the port needs no function for it
                continue
            tried += 1
            conf_n[v[3]] += 1
            if v[1] == k[3]:
                right += 1
                conf_right[v[3]] += 1
            else:
                notes.append('control %s (%s) WRONG: said %s %s [%s], truth %s' % (rid, k[1], v[1], v[2], v[3], k[3]))
            continue
        ok = same_def(v[2], k[4]) and v[1] in ('wired', 'covered')     # the right port function, either way of having it
        if not ok and v[1] == 'missing':
            # a control called missing: it never reaches the ledger (missing rows are read in the main session), so it
            # is counted apart from the wrong answers the bar is about
            falsemiss += 1
            notes.append('control %s (%s) called missing [%s], truth %s %s' % (rid, k[1], v[3], k[3], k[4]))
            continue
        if not ok and k[3] == 'covered' and v[1] in ('covered', 'replaced', 'compiler'):
            notes.append('control %s (%s) not scored: said %s %s, a hand verdict has covered %s' % (rid, k[1], v[1], v[2], k[4]))
            continue          # covered somewhere else can be as right as the hand verdict
        tried += 1
        conf_n[v[3]] += 1
        if ok:
            right += 1
            conf_right[v[3]] += 1
        else:
            notes.append('control %s (%s) WRONG: said %s %s [%s], truth %s %s' % (rid, k[1], v[1], v[2], v[3], k[3], k[4]))
    score = right / tried if tried else 0.0
    missing_rows = [rid for rid in key if rid not in rows]
    if missing_rows:
        notes.append('%d rows without a verdict: %s' % (len(missing_rows), ' '.join(missing_rows[:12])))
    accepted, left = [], []
    claims = collections.defaultdict(list)
    for rid, v in rows.items():
        k = key[rid]
        if k[2] in ('control', 'skipped control'):
            continue
        a, ans, port, conf, ev = k[1], v[1], v[2], v[3], v[4]
        if ans in ('missing', 'unclear'):
            left.append((a, ans, port, conf, ev, pid))
            continue
        auto, argbad = 0, ''
        if ans in ('wired', 'covered'):
            loc, name = port.split(' ', 1)
            f = loc.rsplit(':', 1)[0]
            name = name.strip()
            if name not in S.defs and '(' in name and not name.startswith('operator()'):
                name = name.split('(')[0].strip()         # a reader wrote the argument list too
            ln = loc.rsplit(':', 1)[1]
            if (f, name) not in defs:
                # a definition the index does not hold (= default, a method written inside its class): the port carries
                # the code at that line, so the answer is `covered` there, when the line really names the method
                try:
                    text = S.text(f)
                    near = ' '.join(text[max(0, int(ln) - 2):int(ln) + 2])
                except (OSError, ValueError):
                    near = ''
                short = name.split('(')[0].rsplit('::', 1)[-1].strip() or name
                if short not in near:
                    left.append((a, 'refused', port, conf, 'the port has no such definition at that line | ' + ev, pid))
                    continue
                ans = 'covered'
                line = (int(ln), '')
            else:
                line = min(defs[(f, name)], key=lambda d: abs(d[0] - int(ln)) if ln.isdigit() else 0)
            port = '%s:%d %s' % (f, line[0], name)
            if ans == 'wired':
                if line[1] or not w.free(name) and S.def_count[name] == 1:
                    left.append((a, 'refused', port, conf, 'that definition already has a Windows function | ' + ev, pid))
                    continue
                pa = S.port_arg_bytes(name) if S.def_count[name] == 1 else None
                if a in S.pops and pa is not None and S.pops[a] not in (pa, 0):
                    argbad = 'argument bytes disagree (Windows pops %s, the port takes %s)' % (S.pops[a], pa)
            try:
                body = '\n'.join(S.text(f)[line[0] - 1:line[0] - 1 + winport.def_body_lines(S, f, line[0])])
            except (OSError, IndexError):
                body = ''
            for x in S.wseq.get(a, ()):
                y = S.port_of_win.get(x)
                if y and re.search(r'\b%s\b' % re.escape(y.rsplit('::', 1)[-1]), body):
                    auto += 1
            if S.def_count[name] == 1:
                auto += sum(1 for x in CT.wvals(a) if x in CT.holds.get(name, ()))
        if argbad and not (conf == 'high' and auto >= 2):
            # a struct passed by value on Windows and by reference in the port differs too: taken only when the reader
            # is sure and the check itself finds two things both sides share
            left.append((a, 'refused', port, conf, argbad + ' | ' + ev, pid))
            continue
        if conf == 'low' or (conf == 'medium' and not auto and not MEDIUM):
            left.append((a, 'weak ' + ans, port, conf, ev, pid))
            continue
        if ans == 'wired':
            claims[port].append(a)
        accepted.append((a, ans, port, '%s %s, %s%s: %s' % (pid, rid, conf, ', check found %d shared' % auto if auto else '', ev[:300])))
    dup = {p for p, v in claims.items() if len(v) > 1}
    for r in [r for r in accepted if r[1] == 'wired' and r[2] in dup]:
        accepted.remove(r)
        left.append((r[0], 'refused', r[2], '', 'two rows of the packet claim this definition | ' + r[3], pid))
    if not quiet:
        kinds = collections.Counter(r[1] for r in accepted)
        print('%s: controls %d right of %d (%.0f%%; %d not answered, %d called missing)%s; rows %d: accepted %d (%s), left %d (%s)' % (
            pid, right, tried, 100 * score, unclear, falsemiss, '' if score >= BAR else '  UNDER THE BAR',
            len(rows), len(accepted), ', '.join('%s %d' % x for x in kinds.most_common()),
            len(left), ', '.join('%s %d' % x for x in collections.Counter(r[1] for r in left).most_common())))
        print('   controls by confidence: ' + ', '.join('%s %d/%d' % (c, conf_right[c], conf_n[c]) for c in ('high', 'medium', 'low') if conf_n[c]))
        for n in notes:
            print('   ' + n)
    return dict(score=score, tried=tried, right=right, accepted=accepted, left=left, notes=notes,
                conf_right=conf_right, conf_n=conf_n, falsemiss=falsemiss, disputes=disputes)


def ingest():
    w = World(TOOL)
    CT = winport.Content(w.S)
    allacc, allleft, under = [], [], []
    tot_r = tot_n = tot_m = 0
    alldisp = []
    cr, cn = collections.Counter(), collections.Counter()
    for pid in sorted(os.listdir(PK)):
        if not os.path.exists(os.path.join(PK, pid, 'verdicts.tsv')):
            continue
        r = check(pid, w, CT, quiet=True)
        tot_r += r['right']
        tot_n += r['tried']
        tot_m += r['falsemiss']
        alldisp += r['disputes']
        for c in ('high', 'medium', 'low'):
            cr[c] += r['conf_right'][c]
            cn[c] += r['conf_n'][c]
        if r['score'] < BAR or r['tried'] < 3:
            under.append('%s %.0f%% of %d' % (pid, 100 * r['score'], r['tried']))
            continue
        allacc += r['accepted']
        allleft += r['left']
    seen, new = {}, []
    for a, ans, port, ev in allacc:
        if a in seen:
            continue
        seen[a] = 1
        new.append(dict(address=a, answer=ans, port=port if ans in ('wired', 'covered') else '', evidence=ev))
    claimed = collections.Counter(r['port'] for r in new if r['answer'] == 'wired')
    dups = {p for p, n in claimed.items() if n > 1}
    new = [r for r in new if not (r['answer'] == 'wired' and r['port'] in dups)]
    W.write_answers(TOOL, new)
    with open(LEFT, 'w', encoding='utf-8') as f:
        f.write('address\tverdict\tport\tconfidence\tevidence\tpacket\n')
        for r in allleft:
            f.write('\t'.join(r) + '\n')
    differs = []
    for pid in sorted(os.listdir(PK)):
        vp = os.path.join(PK, pid, 'verdicts.tsv')
        if os.path.exists(vp):
            key = {c[0]: c[1] for c in W.rows(os.path.join(KEYS, pid + '.tsv'))}
            for c in W.rows(vp, skip=0):
                if len(c) > 4 and 'DIFFERS:' in c[4] and c[0] in key:
                    differs.append((key[c[0]], c[2], c[4][c[4].index('DIFFERS:'):], pid))
    with open(os.path.join(W.N, 'packet-differs.tsv'), 'w', encoding='utf-8') as f:
        f.write('address\tport function\twhat the reader saw\tpacket\n')
        for r in differs:
            f.write('\t'.join(r) + '\n')
    print('port differences the readers noted: %d (re/names/packet-differs.tsv)' % len(differs))
    print('ingest: %d answers written (%s); %d rows left to read (%s); %d definitions claimed across packets set aside' % (
        len(new), ', '.join('%s %d' % x for x in collections.Counter(r['answer'] for r in new).most_common()),
        len(allleft), ', '.join('%s %d' % x for x in collections.Counter(r[1] for r in allleft).most_common()), len(dups)))
    with open(os.path.join(W.N, 'packet-twin-disputes.tsv'), 'w', encoding='utf-8') as f:
        f.write('address\treader answer\tport function\tevidence\tpacket\n')
        for r in alldisp:
            f.write('\t'.join(r) + '\n')
    print('twin-pass answers a reader disputes: %d (re/names/packet-twin-disputes.tsv)' % len(alldisp))
    print('controls over all packets: %d right of %d answered (%.1f%%), %d more called missing; %s' % (
        tot_r, tot_n, 100.0 * tot_r / max(1, tot_n), tot_m, ', '.join('%s %d/%d' % (c, cr[c], cn[c]) for c in ('high', 'medium', 'low') if cn[c])))
    if under:
        print('packets under the bar, nothing taken: ' + '; '.join(under))


def nxt(n):
    """the next packets to hand out: most rows with a paired caller first; marks them started"""
    rows = [c for c in W.rows(os.path.join(W.N, 'packet-index.tsv'))]
    rows.sort(key=lambda c: -int(c[4]) / max(1, int(c[1])))
    out = []
    for c in rows:
        d = os.path.join(PK, c[0])
        if os.path.exists(os.path.join(d, 'verdicts.tsv')) or os.path.exists(os.path.join(d, 'reader.started')):
            continue
        open(os.path.join(d, 'reader.started'), 'w').close()
        out.append(c[0])
        if len(out) >= n:
            break
    print(' '.join(out))


def turn(n):
    """one step of the reading loop: score every packet read since the last step, then name the packets that fill the
    readers back up to n"""
    w = World(TOOL)
    CT = winport.Content(w.S)
    out = 0
    for pid in sorted(os.listdir(PK)):
        d = os.path.join(PK, pid)
        if os.path.exists(os.path.join(d, 'verdicts.tsv')) and not os.path.exists(os.path.join(d, 'checked')):
            check(pid, w, CT)
            open(os.path.join(d, 'checked'), 'w').close()
    for pid in os.listdir(PK):
        d = os.path.join(PK, pid)
        if os.path.exists(os.path.join(d, 'reader.started')) and not os.path.exists(os.path.join(d, 'verdicts.tsv')):
            out += 1
    print('out with readers: %d' % out)
    if n > out:
        nxt(n - out)


def status():
    built = sorted(d for d in os.listdir(PK) if os.path.exists(os.path.join(PK, d, 'packet.md')))
    read = [d for d in built if os.path.exists(os.path.join(PK, d, 'verdicts.tsv'))]
    print('packets built %d, read %d, to read %d' % (len(built), len(read), len(built) - len(read)))


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a:
        sys.exit('see the header')
    if a[0] == '--build':
        build(int(a[1]) if len(a) > 1 else 40)
    elif a[0] == '--rebuild':
        rebuild(a[1:])
    elif a[0] == '--check':
        w = World(TOOL)
        CT = winport.Content(w.S)
        for pid in a[1:]:
            check(pid, w, CT)
    elif a[0] == '--ingest':
        ingest()
    elif a[0] == '--next':
        nxt(int(a[1]) if len(a) > 1 else 3)
    elif a[0] == '--turn':
        turn(int(a[1]) if len(a) > 1 else 3)
    elif a[0] == '--status':
        status()
