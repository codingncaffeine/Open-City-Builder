#!/usr/bin/env python3
# Phase 6l: which port functions the coverage runs entered.
#   python3 -I tools/names/port_ran.py REGEX [EXE HITS...]
# Prints every function of the coverage build whose name matches REGEX, with one column per hits file: a letter (C for
# the first file, T for the second, then 3, 4...; by default C = the city scenario, T = the build scenario) when that run entered it, - when it did not. Defaults as port_frontier.py.
import os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W
exe = sys.argv[2] if len(sys.argv) > 2 else os.path.join(W.ROOT, 'native', 'build', 'sc4_game_linux_cover')
files = sys.argv[3:] or [os.path.join(W.ROOT, 'scratch/s19/out/s125', n) for n in ('port-hits-city.txt', 'port-hits-build.txt')]
for h in files:
    if os.path.getmtime(h) < os.path.getmtime(exe):
        sys.exit('%s is older than %s: the hits are addresses in the build that wrote them, run the scenarios again' % (h, exe))
out = subprocess.run(['nm', '-C', '--defined-only', exe], capture_output=True, text=True, check=True).stdout
by = {}
for line in out.splitlines():
    p = line.split(' ', 2)
    if len(p) == 3 and p[1] in 'tTwW':
        by[int(p[0], 16)] = p[2]
runs = [{int(l, 16) for l in open(f) if l.strip()} for f in files]
marks = 'CT3456789'
pat = re.compile(sys.argv[1])
for a, n in sorted(by.items(), key=lambda kv: kv[1]):
    if pat.search(n):
        print('%s  %s' % (' '.join(marks[i % 9] if a in r else '-' for i, r in enumerate(runs)), n[:150]))
