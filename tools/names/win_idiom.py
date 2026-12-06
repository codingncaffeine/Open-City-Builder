#!/usr/bin/env python3
# Phase 6l (s123): a few compiler / template idioms among the open Windows functions that need no reading, found by
# grouping open functions with identical bodies. Each rule is a strict shape test on the decompile:
#   creator   allocate N bytes, construct in place (class table stores, at most one base-constructor call), return
#             the object: the class factory's creator with the constructor inlined. The port makes every class of a
#             director through DirectorMake.                                           -> covered by DirectorMake
#   release   a smart pointer destructor: if the held pointer is set, Release() it     -> replaced
#   pool      take a block from a per-class free-list pool and count it                -> replaced
#   table     a function that only stores one class table pointer                      -> compiler
#   python3 -I tools/names/win_idiom.py     writes answers (tool win_idiom.py), then win_ledger.py
import collections, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402

TOOL = 'win_idiom.py'
MAKE = 'native/src/rz/COMDirectors.cpp:17 DirectorMake'
led = {W.a8(c[0]): c + [''] * (8 - len(c)) for c in W.rows(W.LEDGER) if len(c) >= 5}
DECL = re.compile(r'^  [A-Za-z_][\w \*]*\b\w+( \[\d+\])*;$')

def body(a):
    t = W.decompile(a).split('\n')[2:]
    t = [l.strip() for l in t if l.strip() and not DECL.match(l) and not l.strip().startswith('/*')]
    return t[1:] if t else []          # without the signature line

def kind(a, size):
    b = body(a)
    s = ' '.join(b)
    calls = re.findall(r'\b(?:thunk_)?FUN_[0-9a-f]{8}\(', s)
    if size <= 110 and re.search(r'= \(undefined4 \*\)FUN_005e55e0\(0x[0-9a-f]+\);|= \(undefined4 \*\)FUN_005e55e0\(\d+\);', s) \
            and '&PTR_' in s and len(calls) <= 2 and '(**' not in s and re.search(r'return puVar1( \+ 0x[0-9a-f]+)?;', s) \
            and 'param_' not in s:
        return 'covered', MAKE, 'creator with the constructor inlined: allocates the object, stores its class tables and zeroed fields, returns it'
    if size <= 80 and 'ExceptionList' in s and s.count('(**(code **)') == 1 and '+ 8))()' in s and not calls or \
            (size <= 80 and len(calls) == 1 and 'FUN_00a6' in s and s.count('(**(code **)') == 1 and '+ 8))()' in s and 'ExceptionList' in s):
        return 'replaced', '', 'smart pointer destructor: releases the held object when there is one (the port uses its ref-count template)'
    if size <= 50 and re.search(r'\+ 8\);.*FUN_0090cf9a\(\).*\+ 8\) = \*puVar1;.*\+ 0xc\) \+ 1;', s) and len(calls) == 1:
        return 'replaced', '', 'takes a block from a per-class free-list pool and counts it (small object allocator)'
    if size <= 48 and re.fullmatch(r'\{ iVar1 = FUN_005e55e0\((?:0x[0-9a-f]+|\d+)\); if \(iVar1 (?:!= 0\) \{ (?:uVar2|iVar1) = FUN_[0-9a-f]{8}\(\);.*|== 0\) \{ iVar1 = 0; \} else \{ iVar1 = FUN_[0-9a-f]{8}\(\); \}.*)', s) \
            and len(calls) == 2 and '(**' not in s and 'param_' not in s:
        return 'covered', MAKE, 'creator: allocates the object and runs its constructor, nothing else'
    if size <= 70 and re.search(r'& 0xffff[e8c0]000;', s) and re.search(r'\+ 0xc\) \+ -1;', s) and '(**' not in s:
        return 'replaced', '', 'returns a block to its per-class free-list pool (page header found by masking the address)'
    if size <= 8 and re.fullmatch(r'\{ \*param_1 = &PTR_\w+; return; \}', s):
        return 'compiler', '', 'stores one class table pointer and returns (base constructor or destructor step), no source of its own'
    return None

out = []
for a, c in led.items():
    if c[4] != 'open' and c[7] != TOOL:
        continue
    k = kind(a, int(c[1]) if c[1].isdigit() else 999)
    if k:
        out.append(dict(address=a, answer=k[0], port=k[1], evidence=k[2]))
W.write_answers(TOOL, out)
print('%d answers' % len(out), dict(collections.Counter(r['answer'] for r in out)))
