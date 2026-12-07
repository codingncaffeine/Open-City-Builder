#!/usr/bin/env python3
# Phase 6n: the press sweep's results from the session logs (scratch/s137/sweep/runs/*.log, tools/ui/sweep.py). One row per
# button ID, its strongest result across every pose it was pressed in:
#   CRASH    the session crashed right after the press
#   UNWIRED  an SC4_UNWIRED line was printed between the press and the next one
#   ACTED    a window was shown or hidden, a toggle changed, the city tool changed or a dialog ran
#   NOTHING  none of that (a radio already on, an effect the state does not cover, or a dead button)
# with the scripts / captions of the ID from re/ui/controls.tsv and the static class from re/ui/static-diff.tsv.
#   python3 -I tools/ui/sweep_report.py [RUNS]   -> re/ui/sweep-report.tsv and a summary
import collections
import glob
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
RUNS = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'scratch', 's137', 'sweep', 'runs-buttons')
PRESS = re.compile(r'^press (\d+) ([0-9a-f]{8}) "(.*)":(.*)$')
RANK = {'CRASH': 4, 'UNWIRED': 3, 'ACTED': 2, 'NOTHING': 1}

texts = collections.defaultdict(set)
for line in open(os.path.join(ROOT, 're', 'ui', 'controls.tsv'), encoding='utf-8'):
    c = line.rstrip('\n').split('\t')
    if c[0] != 'group' and c[6]:
        texts[c[2][2:].zfill(8) if c[2].startswith('0x') else c[2]].add(c[6])
static = {}
if os.path.exists(os.path.join(ROOT, 're', 'ui', 'static-diff.tsv')):
    for line in open(os.path.join(ROOT, 're', 'ui', 'static-diff.tsv'), encoding='utf-8'):
        c = line.rstrip('\n').split('\t')
        if c[0] != 'id':
            static[c[0][2:]] = c[1]

best = {}
for log in sorted(glob.glob(os.path.join(RUNS, '*.log'))):
    lines = open(log, encoding='utf-8', errors='replace').read().splitlines()
    current = None
    for line in lines:
        m = PRESS.match(line)
        if m:
            bid, effect = m.group(2), m.group(4).strip()
            cls = 'NOTHING' if effect == 'nothing' else 'ACTED'
            current = [bid, cls, effect, m.group(3), os.path.basename(log)]
        elif current and 'UNWIRED' in line and 'loose adv' not in line and 'plug-in text effec' not in line:
            current[1], current[2] = 'UNWIRED', line.strip()[:120]
        elif current and 'crashed ====' in line:
            current[1], current[2] = 'CRASH', 'crashed'
        if current and (m or 'crashed ====' in line or 'UNWIRED' in line):
            old = best.get(current[0])
            if not old or RANK[current[1]] > RANK[old[1]]:
                best[current[0]] = list(current)

out = os.path.join(ROOT, 're', 'ui', 'sweep-report.tsv')
counts = collections.Counter(v[1] for v in best.values())
with open(out, 'w', encoding='utf-8') as f:
    f.write('button\tclass\teffect\tstatic\tcaption\ttext\tsession\n')
    for bid, (b, cls, effect, caption, session) in sorted(best.items(), key=lambda kv: (-RANK[kv[1][1]], kv[0])):
        f.write('\t'.join([bid, cls, effect, static.get(bid, '-'), caption, ' | '.join(sorted(texts.get(bid, ())))[:100], session]) + '\n')
print(dict(counts), 'of', len(best), 'buttons ->', out)
