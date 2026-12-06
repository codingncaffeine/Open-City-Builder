#!/usr/bin/env python3
"""Port side of a packet: the bodies of the port definitions its packet.md lists as having no Windows function yet.

    python3 -I tools/names/packet_port.py P0120 [P0121 ...]     writes re/names/packets/Pnnn/port.md
    python3 -I tools/names/packet_port.py --sheet P0120 [...]   writes re/names/packets/Pnnn/sheet.md

A packet names the port files its stretch lives in and, per file, the definitions no Windows function has been matched
to (line Name). This prints each of those definitions with its body, comments and blank lines dropped, so a packet is
read in one pass without opening the port files one by one. Long bodies are cut at CAP lines (the line range is
printed, so the rest can be read from the file).
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PACKETS = os.path.join(ROOT, 're', 'names', 'packets')
CAP = int(os.environ.get('PORT_CAP', '45'))

def body(lines, start):
    """Lines of the definition that begins on 1-based line `start`: up to the matching brace, or the first ';'."""
    depth, seen, out = 0, False, []
    for i in range(start - 1, min(len(lines), start + 600)):
        s = lines[i]
        code = re.sub(r'//.*', '', s)
        code = re.sub(r'"(\\.|[^"\\])*"', '""', code)
        out.append((i + 1, s))
        for c in code:
            if c == '{':
                depth += 1; seen = True
            elif c == '}':
                depth -= 1
        if seen and depth <= 0:
            break
        if not seen and ';' in code:
            break
    return out

def clean(rows):
    keep = []
    for n, s in rows:
        t = s.rstrip()
        if not t.strip() or t.strip().startswith('//'):
            continue
        keep.append(re.sub(r'\s+//.*$', '', t))
    return keep

def port_side(pid):
    src = open(os.path.join(PACKETS, pid, 'packet.md')).read()
    part = src.split('## Port files this stretch lives in', 1)[1].split('## The functions', 1)[0]
    out = [f'# {pid}: port definitions with no Windows function yet', '']
    for m in re.finditer(r'^### (\S+) \(.*?\)\n(?:definitions[^\n]*\n([^\n]*)\n)?', part, re.M):
        path, defs = m.group(1), m.group(2) or ''
        try:
            lines = open(os.path.join(ROOT, path), errors='replace').read().split('\n')
        except OSError:
            continue
        out.append(f'## {path}')
        last_end = 0
        for d in defs.split(', '):
            dm = re.match(r'(\d+) (.+)', d.strip())
            if not dm:
                continue
            ln, name = int(dm.group(1)), dm.group(2)
            if ln <= last_end:
                continue            # written inside a body already printed (a method inside its class)
            rows = body(lines, ln)
            end = rows[-1][0] if rows else ln
            text = clean(rows)
            if len(rows) > 3:
                last_end = end
            if len(text) <= 1:
                out.append(f'{ln}: {text[0].strip() if text else name}')
                continue
            out.append(f'--- {ln}-{end} {name}')
            out.extend(text[:CAP])
            if len(text) > CAP:
                out.append(f'    ... {len(text) - CAP} more lines to {end}')
        out.append('')
    dst = os.path.join(PACKETS, pid, 'port.md')
    open(dst, 'w').write('\n'.join(out) + '\n')
    return dst, sum(len(x) + 1 for x in out)

def sheet(pid):
    """packet.md cut down for one-pass reading: each row's decompile capped (head and tail kept), declarations of
    locals dropped, the unmatched-definition lists capped per file. Written to Pnnn/sheet.md."""
    head_n, tail_n = int(os.environ.get('SHEET_HEAD', '22')), int(os.environ.get('SHEET_TAIL', '6'))
    src = open(os.path.join(PACKETS, pid, 'packet.md')).read().split('\n')
    out, code, in_code = [], [], False
    # rows the library classifier scores as library-like (win_lib.py) keep only a few lines of their body
    scores, lib = {}, set()
    sp = os.path.join(ROOT, 're', 'names', 'win-lib-scores.tsv')
    if os.path.exists(sp):
        for ln in open(sp).read().split('\n')[1:]:
            if '\t' in ln:
                a, v = ln.split('\t')
                scores[a] = float(v)
        kp = os.path.join(ROOT, 're', 'names', 'packet-keys', pid + '.tsv')
        for ln in open(kp).read().split('\n'):
            c = ln.split('\t')
            if len(c) > 1 and scores.get(c[1][-8:].lower(), -9) >= float(os.environ.get('SHEET_LIB', '1.5')):
                lib.add(c[0])
    # the learned pairing's best candidates (win_pair.py) are printed under each row with their bodies, so the port
    # side is read in the same pass; rows of every kind get them, library-like rows excepted
    cands = {}
    kp = os.path.join(ROOT, 're', 'names', 'packet-keys', pid + '.tsv')
    key = {c[0]: c[1][-8:].lower() for c in (ln.split('\t') for ln in open(kp).read().split('\n')) if len(c) > 1 and c[0].startswith('R')}
    if os.environ.get('SHEET_CANDS', '1') != '0':
        import subprocess
        r = subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'names', 'win_pair.py'), '--cands'] + sorted(set(key.values())),
                           capture_output=True, text=True)
        for ln in r.stdout.split('\n'):
            c = ln.split('\t')
            if len(c) >= 4:
                cands[c[0]] = [(c[i], c[i + 1], float(c[i + 2])) for i in range(1, len(c) - 2, 3)]
    shown = set()
    def cand_lines(rid):
        got = cands.get(key.get(rid, ''), [])
        floor = float(os.environ.get('SHEET_FLOOR', '1.5'))
        got = [g for g in got if g[2] >= floor]
        if rid in lib or not got:
            return []
        o = ['candidates (score):']
        for n, (loc, name, sc) in enumerate(got):
            f, ln = loc.rsplit(':', 1)
            o.append('  [%d] %s %s (%.1f)' % (n + 1, loc.replace('native/src/', ''), name, sc))
            lead = got[0][2] - got[1][2] if len(got) > 1 else 9.0
            if loc in shown:
                o[-1] += '  (body above)'
                continue
            if n == 0 or (n == 1 and lead < 2.0):
                shown.add(loc)
                try:
                    lines = open(os.path.join(ROOT, f), errors='replace').read().split('\n')
                except OSError:
                    continue
                text = clean(globals()['body'](lines, int(ln)))
                cap = 14 if n == 0 else 9
                o.extend('      ' + t.strip()[:150] for t in text[:cap])
                if len(text) > cap:
                    o.append('      ... %d more lines' % (len(text) - cap))
        return o
    cur = ''
    decl = re.compile(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$')
    for line in src:
        if line.startswith('```'):
            if in_code:
                body = [c for c in code if not decl.match(c) and not c.startswith('/* WARNING')]
                if cur in lib and len(body) > 9:
                    body = body[:7] + ['  ... %d lines, library-like ...' % (len(body) - 7)]
                elif len(body) > head_n + tail_n + 3:
                    body = body[:head_n] + [f'  ... {len(body) - head_n - tail_n} lines ...'] + body[-tail_n:]
                out.extend(body)
                out.extend(cand_lines(cur))
                code = []
            in_code = not in_code
            continue
        if line.startswith('### R'):
            cur = line.split()[1]
        if in_code:
            code.append(line)
        elif line.startswith('definitions no Windows function has yet'):
            continue
        elif line.strip():
            out.append(line if len(line) < 900 else line[:900] + ' ...')
    dst = os.path.join(PACKETS, pid, 'sheet.md')
    open(dst, 'w').write('\n'.join(out) + '\n')
    return sum(len(x) + 1 for x in out)

if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == '--sheet':
        for pid in a[1:]:
            print(f'{pid}: sheet {sheet(pid)} bytes')
    else:
        for pid in a:
            dst, n = port_side(pid)
            print(f'{pid}: {n} bytes')
