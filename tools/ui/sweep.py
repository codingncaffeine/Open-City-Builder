#!/usr/bin/env python3
# Phase 6n step 5: the port's press sweep. Starts in a loaded city (the simulation held, scenario verb holdpause) and runs
# `presssweep ROOT FROM` over the main window; every window a press opens becomes a pose of its own: a fresh session
# replays the path of clicks that opened it (tapid) and sweeps the buttons under it. A sweep that stops (the state could
# not be restored) or ends (a press quit the game) resumes in a new session after that press. Each session is one
# sandboxed run of scratch/s19/run-linux.sh (fresh HOME, game data read-only); JOBS sessions run at once on cores 8-15.
# Output: re/ui/sweep.tsv (pose path, root, index, button, caption, what changed) and the session logs under
# scratch/s137/sweep/runs.
#   [SC4_SWEEPKINDS=buttons|others|all] python3 -I tools/ui/sweep.py [--depth 4] [--jobs 3] [--max 400] [--city NAME]
# Dialogs end through their own Cancel / Close button (SC4_MODALCLOSE=1), so the game's code after a dialog runs as in play.
import argparse
import concurrent.futures as cf
import os
import re
import subprocess
import threading

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
S = os.path.join(ROOT, 'scratch')
KINDS = os.environ.get('SC4_SWEEPKINDS', 'buttons')
RUNS = os.path.join(S, 's137', 'sweep', 'runs-' + KINDS)
OUT = os.path.join(ROOT, 're', 'ui', 'sweep-%s.tsv' % KINDS)
PRESS = re.compile(r'^press (\d+) ([0-9a-f]{8})(?: "(.*)")?:(.*)$')
CPUSETS = ['8-10', '11-13', '14-15']

ap = argparse.ArgumentParser()
ap.add_argument('--depth', type=int, default=4)
ap.add_argument('--jobs', type=int, default=3)
ap.add_argument('--max', type=int, default=400)
ap.add_argument('--city', default='Big City Tutorial')
args = ap.parse_args()
os.makedirs(RUNS, exist_ok=True)

lock = threading.Lock()
visited = {'00000000'}
rows = []
sessions = 0
serial = 0


def run(path, root, start, cpus):
    global serial
    with lock:
        serial += 1
        name = 's137sw_%s_%04d' % (KINDS[0], serial)
    lines = ['wait-region 60000', 'open-city ' + args.city, 'wait-city 60000', 'tutorialend', 'holdpause', 'frames 10']
    for pid in path:
        lines += ['tapid ' + pid, 'frames 10']
    lines += ['presssweep %s %d' % (root, start), 'quit']
    with open(os.path.join(S, 's19', 'out', name + '.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    log = os.path.join(RUNS, name + '.log')
    with open(log, 'w') as f:
        subprocess.run(['taskset', '-c', cpus, 'nice', '-n', '10', 'bash', os.path.join(S, 's19', 'run-linux.sh'),
                        'sc4_game_linux', '--size', '1600x1000', '--script', '/tmp/out/%s.txt' % name],
                       stdout=f, stderr=subprocess.STDOUT, env=dict(os.environ, SC4_DEBUG='1', SC4_MODALCLOSE='1', SC4_SWEEPKINDS=KINDS, KIT_TIMEOUT='600'), cwd=S)
    os.remove(os.path.join(S, 's19', 'out', name + '.txt'))
    return name, open(log, encoding='utf-8', errors='replace').read().splitlines()


def handle(pose, result):
    """parse one session: rows, new poses, and the resume (or None)"""
    path, root, start = pose
    name, lines = result
    pressed, status, new = [], 'ended', []
    for line in lines:
        m = PRESS.match(line)
        if m and not line.startswith('presssweep'):
            k, bid, caption, effect = int(m.group(1)), m.group(2), m.group(3) or '', m.group(4).strip()
            pressed.append(k)
            rows.append(('>'.join(path) or '-', root, k, bid, caption, effect, name))
            if len(path) < args.depth and 'dialogs' not in effect:
                for w in re.findall(r'\+([0-9a-f]{8})', effect):
                    new.append((path + [bid], w))
        elif line.startswith('presssweep') and line.endswith(': done'):
            status = 'done'
        elif line.startswith('presssweep: stopped at'):
            status = 'stopped'
        elif line.startswith('presssweep') and 'not shown' in line:
            status = 'unreached'
    rows.append(('>'.join(path) or '-', root, -1, '', '', 'session ' + status, name))
    resume = None
    if status in ('stopped', 'ended') and pressed:
        resume = (path, root, max(pressed) + 1)
    return new, resume


def main():
    global sessions
    pending = [([], '00000000', 0)]
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        running = {}
        slot = 0
        while pending or running:
            while pending and len(running) < args.jobs and sessions < args.max:
                pose = pending.pop(0)
                cpus = CPUSETS[slot % len(CPUSETS)]
                slot += 1
                sessions += 1
                running[pool.submit(run, pose[0], pose[1], pose[2], cpus)] = pose
            if not running:
                break
            done, _ = cf.wait(running, return_when=cf.FIRST_COMPLETED)
            for fut in done:
                pose = running.pop(fut)
                new, resume = handle(pose, fut.result())
                if resume:
                    pending.insert(0, resume)
                for path, w in new:
                    if w not in visited:
                        visited.add(w)
                        pending.append((path, w, 0))
            print('sessions %d, pending %d, rows %d' % (sessions, len(pending), len(rows)), flush=True)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        f.write('path\troot\tindex\tbutton\tcaption\teffect\tsession\n')
        for r in rows:
            f.write('\t'.join(str(x) for x in r) + '\n')
    print('%d sessions, %d rows -> %s' % (sessions, len(rows), OUT))


main()
