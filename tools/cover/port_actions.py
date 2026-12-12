#!/usr/bin/env python3
# Phase 18: turns a retail coverage action script (tools/cover/scenarios/*.actions, driven through tools/obinput.c) into a
# port scenario that sends the same input as real SDL events: the port run at 800x600, the original's window size, so the
# client coordinates are the same window points. The port's run then reaches the same input handlers retail's run did.
#   python3 -I tools/cover/port_actions.py ACTIONS > SCENARIO     (run with --size 800x600)
# input click/drag/rdrag/key -> sdlclick / sdldrag / rdrag / key; wait N -> wait N s; `settle N MAX` (retail: until nothing
# new ran for N s) -> the first two become wait-region / wait-city (the screens the port reports), the rest a fixed wait of
# 2N s (software GL runs slower than the original under Wine); mark and shot are dropped; end -> quit.
import sys

# Retail's region clicks land where its pan left the tiles; retail starts from the user's Timbuktu cfg camera, the port's
# sandbox from the default one (the pan itself: kit s96g_regionscroll), so those two clicks name what they hit:
# 600 421 = Rush Hour Tutorial's tile, 748 339 = the city popup's play button (command 0x4a560000), both as real clicks.
REGION = {(600, 421): 'sdlregion @4,2', (748, 339): 'tapid 4a560000'}
VK = {0x1B: 'Escape', 0x0D: 'Return', 0x20: 'Space'}
VK.update({c: chr(c) for c in range(0x30, 0x3A)})
VK.update({c: chr(c) for c in range(0x41, 0x5B)})
out, settles = [], 0
for line in open(sys.argv[1]):
    w = line.split()
    if not w or w[0].startswith('#'):
        continue
    if w[0] == 'input':
        v, a = w[1], [int(x) for x in w[2:]] if w[1] != 'key' else w[2:]
        if v == 'click' and tuple(a) in REGION:
            out.append(REGION[tuple(a)])
        elif v == 'click':
            out.append('sdlclick %d %d' % tuple(a))
        elif v == 'drag':
            out.append('sdldrag %d %d %d %d' % tuple(a))
        elif v == 'rdrag':   # obinput: 30 moves 30 ms apart, released 100 ms later
            out.append('rdrag %d %d %d %d 100' % (a[0], a[1], a[2] - a[0], a[3] - a[1]))
        elif v == 'key':
            out.append('key %s' % VK[int(a[0], 0)])
        else:
            sys.exit('input %s: not translated' % v)
    elif w[0] == 'wait':
        out.append('wait %d' % (float(w[1]) * 1000))
    elif w[0] == 'settle':
        settles += 1
        out.append({1: 'wait-region 3000', 2: 'wait-city 6000'}.get(settles, 'wait %d' % (2000 * int(w[1]))))
    elif w[0] == 'end':
        out.append('quit')
    elif w[0] not in ('mark', 'shot'):
        sys.exit('%s: not translated' % w[0])
if out[-1] != 'quit':
    out.append('quit')
print('\n'.join(out))
