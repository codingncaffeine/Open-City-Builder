#!/usr/bin/env python3
"""tools/names/deeper_sheet.py [CLASS-PREFIX...]: phase 18 step 4, one line per unanswered deeper row, grouped by class.

A deeper row is a function retail ran and the port never ran whose run-time caller the port did not run either (no frontier row
above it). Each line: the row, the GOG callers that reached it in the coverage run (re/names/run-edges-win.tsv, named from
re/names/functions.tsv where the Mac pairing names them) and whether each caller ran in the port (re/names/port-ran-names.txt),
and where the port defines a function of that name (grep of native/src for "Class::Method(").
CAUTION: the port's coverage list has no functions of anonymous namespaces (their symbols are local), so a port caller living in
one (the advisor Lua extensions L_*, many hosts' helpers) shows as "not run" even when it ran; check the source before reading
"not run" as a gap.
"""
import collections, re, subprocess, sys
from pathlib import Path

R = Path(__file__).resolve().parents[2]
N = R / "re/names"
names = {}
for l in (N / "functions.tsv").read_text(errors='replace').splitlines():
    f = l.split('\t')
    if len(f) > 1:
        names[f[0].zfill(8)] = re.sub(r'\(.*', '', f[1])
ran = set((N / "port-ran-names.txt").read_text().split('\n'))
ledger = {}   # GOG address -> (owner, answer, port function)
for l in (N / "win-ledger.tsv").read_text(errors='replace').splitlines()[1:]:
    f = l.split('\t')
    if len(f) > 5: ledger[f[0]] = (f[2], f[4], f[5])
edges = collections.defaultdict(set)
for l in (N / "run-edges-win.tsv").read_text().splitlines():
    f = l.split('\t')
    if len(f) == 3 and f[1] != 'site': edges[f[2]].add(f[0])
answered = {l.split('\t')[0] for l in (N / "frontier-answers.tsv").read_text().splitlines()[1:] if l}
rows = []
for l in (N / "port-deeper.tsv").read_text().splitlines()[1:]:
    f = l.split('\t')
    if len(f) >= 4 and f[3] == '-' and f[0] not in answered: rows.append((f[0], f[1], f[2]))
want = sys.argv[1:]
groups = collections.defaultdict(list)
for win, name, stage in rows:
    cls = name.split('::')[0] if '::' in name else '(free)'
    if want and not any(name.startswith(w) for w in want if not w.startswith('-')) and any(not w.startswith('-') for w in want): continue
    groups[cls].append((win, name, stage))
src = R / "native/src"
def port_def(name):
    if '::' not in name: return '-'
    pat = re.escape(name) + r'\('
    try:
        out = subprocess.run(['grep', '-rnE', '--include=*.cpp', '--include=*.h', '--include=*.mm', pat, str(src)], capture_output=True, text=True).stdout
    except Exception:
        return '?'
    first = out.splitlines()[:1]
    return first[0].split(':', 2)[0].replace(str(src) + '/', '') + ':' + first[0].split(':', 2)[1] if first else 'NOT IN PORT'
for cls in sorted(groups, key=lambda c: (-len(groups[c]), c)):
    print(f"## {cls} ({len(groups[cls])})")
    for win, name, stage in groups[cls]:
        callers = []
        for c in sorted(edges.get(win, [])):
            cn = names.get(c, '?')
            if cn == '?' and c in ledger:
                owner, answer, pf = ledger[c]
                fn = pf.split(' ')[-1] if pf else ''
                state = 'ran' if fn in ran else ('not run' if fn else '?')
                callers.append(f"{c} [{owner}] {answer} -> {pf or '-'} [{state}]")
            else:
                callers.append(f"{c} {cn} [{'ran' if cn in ran else 'not run' if cn != '?' else '?'}]")
        print(f"  {win} {name} ({stage})  port: {port_def(name)}")
        for c in callers[:4]: print(f"      <- {c}")

# --answer: a deeper row every GOG caller of which the ledger answers "replaced" is answered through those callers (step 4).
if '--answer' in sys.argv:
    import subprocess as sp
    n = 0
    for cls in groups:
        for win, name, stage in groups[cls]:
            cs = sorted(edges.get(win, []))
            if not cs: continue
            if all(ledger.get(c, ('', '', ''))[1] == 'replaced' for c in cs):
                who = ', '.join(f"{c} ({ledger[c][0] or 'unowned'})" for c in cs[:4])
                sp.run(['bash', str(R / 'tools/names/frontier_answer.sh'), win, 'replaced',
                        f"deeper row answered through its caller(s): retail reaches {name} only from {who}, which the ledger answers as replaced (the port's own platform / window / script layer stands in for them)"], check=True)
                n += 1
    print(f"answered {n} deeper rows through replaced callers", file=sys.stderr)
