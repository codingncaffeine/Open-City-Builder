#!/usr/bin/env python3
# Phase 18: answers the frontier rows whose skipped callee is a constant getter in the GOG exe (its whole body is
# `mov eax, imm32; ret`, as the GZCOM_<class>CLSID functions are) when the port caller's file uses that same value: by a
# constant defined with it in native/src (constexpr ... NAME = 0x...;) or by the literal. Retail calls the getter, the port
# reads the constant: the same value reaches the same call, so the row is faithful. Only the free GZCOM_<class>CLSID
# getters, and a class's GetGZCLSID where a COM director's constructor calls it directly to register the class
# (GOG 0x4602c1: call 0x4483e0 = cSC4AnimationTickManager::GetGZCLSID in cSC4COMDirector's constructor); a virtual getter
# elsewhere stands for a type test whose port form has to be read.
#   python3 -I tools/names/frontier_const.py [--write]
# Prints each row with its evidence; --write appends the answers that are not in re/names/frontier-answers.tsv yet.
import os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W

consts = {}
for root, _, files in os.walk(os.path.join(W.ROOT, 'native', 'src')):
    for fn in files:
        if fn.endswith(('.h', '.cpp')):
            for m in re.finditer(r'constexpr\s+(?:std::)?u?int32_t\s+(\w+)\s*=\s*(0x[0-9a-fA-F]+)', open(os.path.join(root, fn), errors='replace').read()):
                consts.setdefault(int(m.group(2), 16), set()).add(m.group(1))


def getter_value(win):
    a = int(win, 16)
    out = subprocess.run(['objdump', '-d', '-M', 'intel', '--no-show-raw-insn', '--start-address=0x%x' % a,
                          '--stop-address=0x%x' % (a + 6), W.EXE], capture_output=True, text=True).stdout
    ins = [l.split('\t', 1)[1].strip() for l in out.splitlines() if re.match(r'\s+[0-9a-f]+:\t', l)]
    if len(ins) == 2 and ins[1] == 'ret':
        m = re.fullmatch(r'mov\s+eax,0x([0-9a-f]+)', ins[0])
        if m:
            return int(m.group(1), 16)
    return None


answered = set()
path = os.path.join(W.N, 'frontier-answers.tsv')
if os.path.exists(path):
    answered = {c[0] for c in W.rows(path)}
new, miss = [], []
for r in W.rows(os.path.join(W.N, 'port-frontier.tsv')):
    director = r[3].endswith('::GetGZCLSID') and r[0].endswith('COMDirector') and '::c' in r[0]
    if not (r[3].startswith('GZCOM_') and r[3].endswith('CLSID')) and not director:
        continue   # a virtual getter elsewhere (GetGZCLSID, GetDispatchType...) answers a type test: read those rows one by one
    v = getter_value(r[4])
    if v is None:
        continue
    cf, cl = r[7].rsplit(':', 1)
    text = open(os.path.join(W.ROOT, cf), errors='replace').read()
    names = sorted(n for n in consts.get(v, ()) if re.search(r'\b%s\b' % n, text))
    lit = re.search(r'0x0*%x\b' % v, text, re.I)
    if names or lit:
        how = 'constant %s' % names[0] if names else 'literal 0x%08x' % v
        ev = 'GOG %s = mov eax,0x%08x; ret; the port caller %s (%s) uses the %s' % (r[4], v, r[0], cf, how)
        print('ok  ', r[4], r[3], '|', how)
        if r[4] not in answered:
            new.append((r[4], 'faithful', ev, '-'))
    else:
        miss.append(r)
        print('MISS', r[4], r[3], '0x%08x not in %s' % (v, cf))
print('%d constant getters answered, %d where the caller does not use the value (read them)' % (len(new), len(miss)))
if '--write' in sys.argv and new:
    head = not os.path.exists(path)
    with open(path, 'a') as f:
        if head:
            f.write('win\tanswer\tWindows evidence\tcommit\n')
        for n in new:
            f.write('\t'.join(n) + '\n')
    print('appended', len(new), 'rows to re/names/frontier-answers.tsv')
