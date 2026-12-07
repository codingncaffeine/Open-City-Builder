#!/usr/bin/env python3
# Phase 6n step 5: the port's press sweep. Starts in a loaded city (the simulation held, scenario verb holdpause) and runs
# `presssweep ROOT FROM` over the main window; every window a press opens becomes a pose of its own: a fresh session
# replays the path of clicks that opened it (tapid) and sweeps the buttons under it. A sweep that stops (the state could
# not be restored) or ends (a press quit the game) resumes in a new session after that press. Each session is one
# sandboxed run of scratch/s19/run-linux.sh (fresh HOME, game data read-only); JOBS sessions run at once on cores 8-15.
# A press that runs a dialog becomes a dialog pose: the scenario arms `modalsweep FROM ROOT PREPATH` and clicks the opener,
# and the dialog's controls are pressed from its own modal loop (a window a press inside it shows = a dialog pose of its own,
# reached by PREPATH). The region screen is a second start (no city open).
# Output: re/ui/sweep-KINDS.tsv (pose, root, index, button, caption, what changed) and the session logs under
# scratch/s137/sweep/runs-KINDS.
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
ap.add_argument('--starts', default='city,region', help='city, region or both')
args = ap.parse_args()
os.makedirs(RUNS, exist_ok=True)

lock = threading.Lock()
visited = set()
rows = []
sessions = 0
serial = 0


def pose_name(pose):
    text = pose['start'] + ':' + ('>'.join(pose['path']) or '-')
    if pose['kind'] == 'modal':
        text += ' dialog ' + pose['opener'] + (':' + '>'.join(pose['prepath']) if pose['prepath'] else '')
    return text


def run(pose, start, cpus):
    global serial
    with lock:
        serial += 1
        name = 's137sw_%s_%04d' % (KINDS[0], serial)
    if pose['start'] == 'city':
        # one game day first: the load's pauses (the view's temporary camera pause included) are released, so the speed
        # panel shows the running city before the hold
        lines = ['wait-region 60000', 'open-city ' + args.city, 'wait-city 60000', 'tutorialend', 'wait-days 1 30000', 'holdpause',
                 'frames 10']
    else:
        lines = ['wait-region 60000', 'frames 60']
    for pid in pose['path']:
        lines += ['tapid ' + pid, 'frames 10']
    if pose['kind'] == 'modal':
        lines += ['modalsweep %d %s %s' % (start, pose['root'], ','.join(pose['prepath'])), 'tapid ' + pose['opener'], 'frames 10']
    else:
        lines += ['presssweep %s %d' % (pose['root'], start)]
    lines += ['quit']
    with open(os.path.join(S, 's19', 'out', name + '.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    log = os.path.join(RUNS, name + '.log')
    with open(log, 'w') as f:
        subprocess.run(['taskset', '-c', cpus, 'nice', '-n', '10', 'bash', os.path.join(S, 's19', 'run-linux.sh'),
                        'sc4_game_linux', '--size', '1600x1000', '--script', '/tmp/out/%s.txt' % name],
                       stdout=f, stderr=subprocess.STDOUT, env=dict(os.environ, SC4_DEBUG='1', SC4_MODALCLOSE='1', SC4_SWEEPKINDS=KINDS, KIT_TIMEOUT='600'), cwd=S)
    os.remove(os.path.join(S, 's19', 'out', name + '.txt'))
    return name, open(log, encoding='utf-8', errors='replace').read().splitlines()


def handle(pose, start, result):
    """parse one session: rows, new poses, and the resume index (or None)"""
    name, lines = result
    pressed, status, new = [], 'ended', []
    depth = len(pose['path']) + (1 + len(pose['prepath']) if pose['kind'] == 'modal' else 0)
    for line in lines:
        m = PRESS.match(line)
        if m and not line.startswith('presssweep'):
            k, bid, caption, effect = int(m.group(1)), m.group(2), m.group(3) or '', m.group(4).strip()
            pressed.append(k)
            rows.append((pose_name(pose), pose['root'], k, bid, caption, effect, name))
            if depth >= args.depth or effect.startswith('dialog ended'):
                continue
            if 'dialogs' in effect:   # the press ran a dialog: its controls are a pose of their own
                if pose['kind'] == 'win':
                    new.append(('dlg:' + bid, dict(pose, kind='modal', opener=bid, prepath=[], root='00000000')))
                continue
            for w in re.findall(r'\+([0-9a-f]{8})', effect):
                if pose['kind'] == 'win':
                    new.append((w, dict(pose, path=pose['path'] + [bid], root=w)))
                else:
                    new.append(('dlg:' + pose['opener'] + ':' + w, dict(pose, prepath=pose['prepath'] + [bid], root=w)))
        elif line.startswith('presssweep') and line.endswith(': done'):
            status = 'done'
        elif line.startswith('presssweep: stopped at'):
            status = 'stopped'
        elif line.startswith('presssweep') and 'not shown' in line:
            status = 'unreached'
    if pose['kind'] == 'modal' and not any(l.startswith('modalsweep: dialog') for l in lines):
        status = 'unreached'
    rows.append((pose_name(pose), pose['root'], -1, '', '', 'session ' + status, name))
    resume = None
    if status in ('stopped', 'ended') and pressed:
        resume = max(pressed) + 1
    return new, resume


def main():
    global sessions
    pending = [(dict(start=st, kind='win', path=[], root='00000000', opener='', prepath=[]), 0)
               for st in args.starts.split(',')]
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        running = {}
        slot = 0
        while pending or running:
            while pending and len(running) < args.jobs and sessions < args.max:
                pose, start = pending.pop(0)
                cpus = CPUSETS[slot % len(CPUSETS)]
                slot += 1
                sessions += 1
                running[pool.submit(run, pose, start, cpus)] = (pose, start)
            if not running:
                break
            done, _ = cf.wait(running, return_when=cf.FIRST_COMPLETED)
            for fut in done:
                pose, start = running.pop(fut)
                new, resume = handle(pose, start, fut.result())
                if resume is not None:
                    pending.insert(0, (pose, resume))
                for key, child in new:
                    key = child['start'] + ':' + key
                    if key not in visited:
                        visited.add(key)
                        pending.append((child, 0))
            print('sessions %d, pending %d, rows %d' % (sessions, len(pending), len(rows)), flush=True)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        f.write('pose\troot\tindex\tbutton\tcaption\teffect\tsession\n')
        for r in rows:
            f.write('\t'.join(str(x) for x in r) + '\n')
    print('%d sessions, %d rows -> %s' % (sessions, len(rows), OUT))


main()
