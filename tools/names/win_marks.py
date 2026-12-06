#!/usr/bin/env python3
# Phase 6l (s123): what each marked action of a coverage run tied down. A run of tools/cover/run.sh closes a stage at
# every `mark`; win-cover.tsv keeps, per function, the stage that first reached it. This lists, per stage of one run,
# the OPEN Windows functions first reached there with their size, class hint and run-time callers, so an unnamed
# function carries "runs when: <action>".
#   python3 -I tools/names/win_marks.py RUN        summary per stage, and re/names/win-marks-RUN.tsv
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

run = sys.argv[1]
names = W.names()
led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
callers = {c[0]: c[1] for c in W.rows(os.path.join(W.N, 'win-callers.tsv')) if len(c) > 1}
stages = collections.defaultdict(list)
order = []
for c in W.rows(os.path.join(W.N, 'win-cover.tsv')):
    if len(c) > 1 and c[1].startswith(run + ':'):
        st = c[1].split(':', 1)[1]
        if st not in order:
            order.append(st)
        stages[st].append(W.a8(c[0]))
rows = []
print('stage                     reached   open   open bytes')
for st in order:
    fs = stages[st]
    op = [a for a in fs if led.get(a, [''] * 5)[4] == 'open']
    print('%-24s %8d %6d %12d' % (st, len(fs), len(op), sum(int(led[a][1]) for a in op if led[a][1].isdigit())))
    for a in op:
        cs = [W.plain(names[x]) if x in names else x for x in callers.get(a, '').split(',') if x][:4]
        rows.append((st, a, led[a][1], led[a][2], ', '.join(cs)))
with open(os.path.join(W.N, 'win-marks-%s.tsv' % run), 'w', encoding='utf-8') as f:
    f.write('stage\taddress\tbytes\tclass hint\trun-time callers\n')
    for r in rows:
        f.write('\t'.join(r) + '\n')
print('%d open functions tied to a stage of %s -> re/names/win-marks-%s.tsv' % (len(rows), run, run))
