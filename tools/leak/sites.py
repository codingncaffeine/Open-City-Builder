#!/usr/bin/env python3
# tools/leak/sites.py BINARY LOG [DEPTH=6]
# Resolves the "livesite COUNT +0x.. ..." lines a run printed (scenario verb `livesites`, SC4_LIVESITES=NAME) into
# function names with addr2line: one row per creation stack, the most common first, the first DEPTH frames that are not
# allocation or reference-count plumbing.
import re
import subprocess
import sys

binary, log = sys.argv[1], sys.argv[2]
depth = int(sys.argv[3]) if len(sys.argv) > 3 else 6
rows = []
for line in open(log, errors='replace'):
    if line.startswith('livesite '):
        fields = line.split()
        rows.append((int(fields[1]), fields[2:]))
if not rows:
    sys.exit('no livesite lines in %s' % log)
addresses = sorted({a for _, stack in rows for a in stack})
names = {}
for a in addresses:
    out = subprocess.run(['addr2line', '-f', '-C', '-e', binary, a], capture_output=True, text=True).stdout.splitlines()
    names[a] = re.sub(r'\(.*', '', out[0]) if out else a
plumbing = re.compile(r'^(cGZBuffer::cGZBuffer|operator new|std::|__|cRZAutoRefCount|\?\?$)')
for count, stack in rows:
    frames = [names[a] for a in stack if not plumbing.search(names[a])]
    print('%6d  %s' % (count, '  <  '.join(frames[:depth])))
