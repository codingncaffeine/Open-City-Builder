#!/usr/bin/env python3
# Phase 18: answers the frontier rows that are COM plumbing: a class's factory (Create*, GZCOM_Create*, the director's
# Create<Class> methods), its constructor, destructor or QueryInterface, skipped where retail's director made the object
# through cRZCOMDllDirector::GetClassObject and the port's director makes it through DirectorMake / MakeInterface or
# reaches the interface by a direct cast. The row is answered only when the object does exist in the port's run: another
# method of the same class ran (re/names/port-ran-names.txt, written by tools/names/port_frontier.py). A class none of
# whose methods ran is never created in the port: those rows are printed for reading, never answered here.
#   python3 -I tools/names/frontier_com.py [--write]
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W

ran = {l.strip() for l in open(os.path.join(W.N, 'port-ran-names.txt')) if l.strip()}
ran_by_class = {}
for n in ran:
    if '::' in n:
        ran_by_class.setdefault(n.rsplit('::', 1)[0], []).append(n)
answered = set()
path = os.path.join(W.N, 'frontier-answers.tsv')
if os.path.exists(path):
    answered = {c[0] for c in W.rows(path)}


def created_class(callee):
    """the class the plumbing row makes or wraps, or None when the row is not plumbing"""
    m = re.fullmatch(r'(?:GZCOM_)?Create(c\w+)', callee)
    if m:
        return m.group(1)
    if '::' in callee:
        cls, meth = callee.rsplit('::', 1)
        if meth in ('QueryInterface', 'Create', cls.split('::')[-1], '~' + cls.split('::')[-1]):
            return cls
        m = re.fullmatch(r'Create(\w+)', meth)
        if m and cls.endswith('COMDirector'):
            return 'cSC4' + m.group(1)
    return None


new, read = [], []
for r in W.rows(os.path.join(W.N, 'port-frontier.tsv')):
    cls = created_class(r[3])
    if not cls:
        continue
    others = sorted(n for n in ran_by_class.get(cls, []) if n != r[3])
    if others:
        ev = ('COM plumbing: GOG %s (%s) runs in the object\'s creation through %s; in the port the object exists by another '
              'path: %d other %s methods ran, e.g. %s' % (r[4], r[3], r[0], len(others), cls, others[0]))
        print('ok  ', r[4], r[3], '|', len(others), 'methods ran')
        if r[4] not in answered:
            new.append((r[4], 'faithful', ev, '-'))
    else:
        read.append(r)
        print('READ', r[4], r[3], '| no method of %s ran in the port' % cls)
print('%d plumbing rows answered, %d whose class never ran in the port (read them)' % (len(new), len(read)))
if '--write' in sys.argv and new:
    head = not os.path.exists(path)
    with open(path, 'a') as f:
        if head:
            f.write('win\tanswer\tWindows evidence\tcommit\n')
        for n in new:
            f.write('\t'.join(n) + '\n')
    print('appended', len(new), 'rows to re/names/frontier-answers.tsv')
