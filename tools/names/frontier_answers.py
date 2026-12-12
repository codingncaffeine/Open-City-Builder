#!/usr/bin/env python3
# Phase 18, the answer count: every row of re/names/port-frontier.tsv (a paired function retail ran and the port did not,
# whose caller the port ran) needs a row in re/names/frontier-answers.tsv, and every row of re/names/port-deeper.tsv (its
# caller never ran in the port either) is answered through the frontier rows above it.
#   python3 -I tools/names/frontier_answers.py [--list]
# frontier-answers.tsv columns: win (the skipped callee's Windows address), answer, Windows evidence, commit
#   answer = wired (the port now runs it: a kit or unit sees it) | event (retail's run had an event the port's run lacked; the
#   evidence names the targeted port run in which it ran) | faithful (the GOG decompile reaches it the way the port does not
#   need to: say why) | replaced (a recorded decision, D9 platform layer or D10 every resolution, puts the port's own class in
#   its place: the evidence names the decision and the port's code) | unreachable (no path to it in this build: the evidence names the Windows branch).
# Prints the unanswered frontier rows (--list: all of them, else the first 40), the deeper rows with no frontier row above
# them (they need their own answer row), and the totals. Exit 1 while any row is unanswered.
import collections, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W

ANSWERS = ('wired', 'event', 'faithful', 'replaced', 'unreachable')
ans = {}
path = os.path.join(W.N, 'frontier-answers.tsv')
if os.path.exists(path):
    for c in W.rows(path):
        if len(c) < 3 or c[1] not in ANSWERS or not c[2].strip():
            sys.exit('frontier-answers.tsv: bad row %r (needs win, one of %s, evidence)' % (c, '/'.join(ANSWERS)))
        ans[c[0]] = c[1]
front = list(W.rows(os.path.join(W.N, 'port-frontier.tsv')))
deeper = list(W.rows(os.path.join(W.N, 'port-deeper.tsv')))
open_front = [r for r in front if r[4] not in ans]
orphans = [r for r in deeper if r[0] not in ans and r[3] == '-']
unanswered_above = [r for r in deeper if r[0] not in ans and r[3] != '-' and not all(a in ans for a in r[3].split(','))]
by_caller = collections.Counter(r[0] for r in open_front)
show = open_front if '--list' in sys.argv else open_front[:40]
for r in show:
    print('%s %-50s <- %-40s %s  %s' % (r[4], r[3], r[0], r[5], r[8]))
if len(show) < len(open_front):
    print('  ... %d more (--list)' % (len(open_front) - len(show)))
print('open frontier rows by caller:', ', '.join('%s %d' % kv for kv in by_caller.most_common(15)))
for r in orphans[:20 if '--list' not in sys.argv else None]:
    print('deeper, no frontier row above: %s %s %s' % (r[0], r[1], r[2]))
print('answers: %s' % dict(collections.Counter(ans.values())))
print('frontier %d rows, %d unanswered; deeper %d rows, %d with no frontier row above (need their own answer), %d waiting on an unanswered frontier row'
      % (len(front), len(open_front), len(deeper), len(orphans), len(unanswered_above)))
sys.exit(1 if open_front or orphans or unanswered_above else 0)
