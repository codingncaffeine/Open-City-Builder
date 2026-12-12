#!/usr/bin/env python3
# Phase 6l, where the port's path leaves retail's: paired functions retail ran and the port never ran (as
# tools/names/port_cover.py lists them) whose run-time Windows caller is paired with a port function that DID run. That
# caller holds the branch or the host call that went another way; a callee whose caller never ran either only repeats
# its caller's row. Read a row by finding the callee in the port caller's file, then the host method behind the call.
#   python3 -I tools/names/port_frontier.py [EXE HITS...]
# EXE is the coverage build (native/scripts/build_linux_game.sh cover), HITS its SC4_FUNC_COVERAGE files; the defaults are
# the six runs of 2026-12-12 (s163): tools/cover/scenarios/{city,build,tools}.port.txt at 1280x960, and retail's own action
# scripts city/tools/marks20.actions replayed as real input at 800x600 (tools/cover/port_actions.py). Rebuild and rerun them
# when the source has moved on: the hits are addresses in that EXE.
# Writes re/names/port-frontier.tsv; its last column says whether the caller's file calls the callee's method by name
# ('no call': a host method stands between, the port inlined the logic, or the call is missing: read these first). Many rows are one retail event the port's run did not have (a building going up).
import collections, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W
import port_vtables as PV
exe = sys.argv[1] if len(sys.argv) > 1 else os.path.join(W.ROOT, 'native', 'build', 'sc4_game_linux_cover')
hits = sys.argv[2:] or [os.path.join(W.ROOT, 'scratch/s19/out/s163', 'port-hits-%s.txt' % n) for n in ('city', 'build', 'tools', 'events', 'in-city', 'in-tools', 'in-marks20')]
for h in hits:
    if os.path.getmtime(h) < os.path.getmtime(exe):
        sys.exit('%s is older than %s: the hits are addresses in the build that wrote them, run the scenarios again' % (h, exe))
out = subprocess.run(['nm', '-C', '--defined-only', exe], capture_output=True, text=True, check=True).stdout
by_addr = {}
for line in out.splitlines():
    p = line.split(' ', 2)
    if len(p) == 3 and p[1] in 'tTwW':
        by_addr[int(p[0], 16)] = PV.strip_ns(W.plain(p[2]))
symbols = set(by_addr.values())
ran = set()
for h in hits:
    for line in open(h):
        n = by_addr.get(int(line.strip() or '0', 16))
        if n:
            ran.add(n)
with open(os.path.join(W.N, 'port-ran-names.txt'), 'w') as f:   # what the port ran, for the answer tools
    f.write(''.join(n + '\n' for n in sorted(ran)))
retail = {c[0]: c[1] for c in W.rows(os.path.join(W.N, 'win-cover.tsv'))}
by_win = collections.defaultdict(list)
for f, line, name, win in W.port_defs():
    if win:
        by_win[win].append((PV.strip_ns(name), f, line))
callers = {c[0]: c[1] for c in W.rows(os.path.join(W.N, 'win-callers.tsv'))}
def state(a):
    names = by_win.get(a)
    if not names:
        return 'unpaired'
    if any(n in ran for n, _, _ in names):
        return 'ran'
    if not any(n in symbols for n, _, _ in names):
        return 'inlined'
    return 'skipped'
_text = {}
def calls(path, name):
    """'call' when the caller's file names the callee's method before a '(', else 'no call' (a host method stands between,
    the port inlined the logic, or the call is missing)"""
    if path not in _text:
        try:
            _text[path] = open(os.path.join(W.ROOT, path), encoding='utf-8', errors='replace').read()
        except OSError:
            _text[path] = ''
    method = name.rsplit('::', 1)[-1]
    return 'call' if re.search(r'\b%s\s*\(' % re.escape(method), _text[path]) else 'no call'
rows = []
deeper = []   # skipped callees whose callers never ran either: answered through the frontier row above them
cnt = collections.Counter()
for a, stage in sorted(retail.items()):
    if state(a) != 'skipped':
        continue
    ret = callers.get(a)
    if not ret:
        cnt['no caller captured'] += 1
        continue
    cs = [W.owner_of(int(r, 16)) for r in ret.split(',')]
    cs = [c for c in cs if c]
    if not cs:
        cnt['caller not in a function'] += 1
        continue
    sts = {c: state(c) for c in cs}
    best = next((k for k in ('ran', 'inlined', 'skipped', 'unpaired') if k in sts.values()))
    cnt['caller ' + best] += 1
    if best not in ('ran', 'inlined'):
        deeper.append((a, stage, [c for c in cs if sts[c] == 'skipped']))
    if best in ('ran', 'inlined'):
        c = next(c for c in cs if sts[c] == best)
        n, f, line = by_win[a][0]
        cn, cf, cl = by_win[c][0]
        rows.append((cn, c, best, n, a, stage, '%s:%d' % (f, line), '%s:%d' % (cf, cl), calls(cf, n)))
for k, v in cnt.most_common():
    print('%5d %s' % (v, k))
rows.sort()
with open(os.path.join(W.N, 'port-frontier.tsv'), 'w') as f:
    f.write('caller (port)\tcaller win\tcaller state\tskipped callee\twin\tretail stage\tcallee def\tcaller def\tin the caller\'s file\n')
    for r in rows:
        f.write('\t'.join(r) + '\n')
print(len(rows), 'frontier rows -> re/names/port-frontier.tsv')
# Every deeper row walks its skipped callers up to the frontier callees above it (the row that answers it).
front = {r[4] for r in rows}
skipped_callers = {a: cs for a, _, cs in deeper}
def above(a):
    seen, found = {a}, set()
    todo = list(skipped_callers.get(a, []))
    while todo:
        c = todo.pop()
        if c in seen:
            continue
        seen.add(c)
        if c in front:
            found.add(c)
        else:
            todo.extend(skipped_callers.get(c, []))
    return sorted(found)
with open(os.path.join(W.N, 'port-deeper.tsv'), 'w') as f:
    f.write('skipped callee win\tcallee\tretail stage\tfrontier rows above it (win of the skipped callee there)\n')
    for a, stage, _ in sorted(deeper):
        f.write('%s\t%s\t%s\t%s\n' % (a, by_win[a][0][0], stage, ','.join(above(a)) or '-'))
print(len(deeper), 'deeper rows -> re/names/port-deeper.tsv')
