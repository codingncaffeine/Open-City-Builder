#!/usr/bin/env python3
# Phase 6l step 1, the ledger of the unnamed Windows (GOG 1.1.641) functions: one row per function the phase started
# with (re/names/win-base.tsv), with the answer it has reached.
#   python3 -I tools/names/win_ledger.py            rebuilds re/names/win-ledger.tsv, prints count and bytes per answer
#   python3 -I tools/names/win_ledger.py --check    the controls: a planted wrong answer and a planted rule over named
#                                                   code are both refused
#   python3 -I tools/names/win_ledger.py --open [N] the open functions by owner (top N owners by bytes)
# Answers: wired (the port has a function for it), covered (a port function carries its code), ported (written in this
# phase), replaced (library / platform code the port answers otherwise), not-needed, unreached, open.
# They come from re/names/win-answers.tsv (the passes; winlib.write_answers) and from the Windows rules of
# re/names/unnecessary.tsv (kinds win, win-replaced, win-notneeded, win-unreached; pattern = ADDRESS or LOW-HIGH; kinds
# own-replaced, own-notneeded; pattern = the owner class the structure pass gave, a trailing * for a prefix).
# Refused: an answer for a function outside the base; `wired` to a port definition that does not exist, or that the map
# already pairs with another Windows function, or that two Windows functions claim; a rule whose range holds a function
# the map names (that code has an answer).
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import winlib as W  # noqa: E402


def build(answers, rules, quiet=False, owner_rules=None):
    base, named = W.base(), W.names()
    errors = []
    defs = collections.defaultdict(list)
    for f, line, name, win in W.port_defs():
        defs[(f, name)].append(win)
    paired = sorted(int(w, 16) for ws in defs.values() for w in ws if w and w in named)
    for ans, lo, hi, reason in rules:
        inside = [a for a in paired if lo <= a <= hi]
        if inside:
            errors.append('rule %08x-%08x covers %d functions the port is paired with (first %08x %s)' % (lo, hi, len(inside), inside[0], named['%08x' % inside[0]]))
    orules = W.load_owner_rules() if owner_rules is None else owner_rules
    paired_classes = collections.Counter(W.class_of(named[w]) for ws in defs.values() for w in ws if w and w in named)
    for ans, pat, reason in orules:
        hit = [c for c in paired_classes if c and W.owner_rule([(ans, pat, reason)], c)]
        if hit:
            errors.append('owner rule %s covers a class the port has paired functions of (%s, %d)' % (pat, hit[0], paired_classes[hit[0]]))
    by = collections.defaultdict(list)
    for r in answers:
        if r['address'] not in base:
            errors.append('%s (%s): not one of the functions the phase started with' % (r['address'], r['tool']))
            continue
        if r['answer'] and r['answer'] not in W.ANSWER_KINDS:
            errors.append('%s (%s): unknown answer %s' % (r['address'], r['tool'], r['answer']))
            continue
        by[r['address']].append(r)
    claimed = collections.defaultdict(set)
    for a, rs in by.items():
        hand = any(r['tool'] == 'win_hand.py' and r['answer'] for r in rs)
        for r in rs:
            if hand and r['tool'] != 'win_hand.py':
                continue          # overridden by a verdict read by hand
            if r['answer'] in ('wired', 'ported') and (r['answer'] == 'wired' or r['port']):
                where, _, name = r['port'].partition(' ')
                key = (where.rsplit(':', 1)[0], name)
                if key not in defs:
                    errors.append('%s (%s): wired to %s, which the port does not define' % (a, r['tool'], r['port']))
                elif any(w and w != a and w in named for w in defs[key]) and len(defs[key]) == 1:
                    errors.append('%s (%s): wired to %s, which the map pairs with %s' % (a, r['tool'], r['port'], defs[key][0]))
                else:
                    claimed[r['port']].add(a)
    for port, addrs in claimed.items():
        if len(addrs) > 1:
            errors.append('%s is claimed by %d Windows functions: %s' % (port, len(addrs), ' '.join(sorted(addrs))))
    out = []
    for a in sorted(base):
        rs = by.get(a, [])
        ai = int(a, 16)
        # a verdict read by hand (win_hand.py) overrides every pass; otherwise the strongest answer
        best = next((r for r in rs if r['tool'] == 'win_hand.py' and r['answer']), None)
        for kind in (() if best else W.ANSWER_KINDS):
            best = next((r for r in rs if r['answer'] == kind), None)
            if best:
                break
        owner = next((r['owner'] for r in rs if r['owner']), '')
        role = next((r['role'] for r in rs if r['role']), '')
        if best:
            row = (a, base[a], owner, role, best['answer'], best['port'], best['evidence'], best['tool'])
        else:
            rule = next((r for r in rules if r[1] <= ai <= r[2]), None)
            orule = W.owner_rule(orules, owner) if owner else None
            if rule:
                row = (a, base[a], owner, role, rule[0], '', rule[3][:160], 'rule %08x-%08x' % (rule[1], rule[2]))
            elif orule:
                row = (a, base[a], owner, role, orule[0], '', orule[2][:160], 'owner rule ' + orule[1])
            else:
                row = (a, base[a], owner, role, 'open', '', '', '')
        out.append(row)
    return out, errors


def report(out):
    tot, byt = collections.Counter(), collections.Counter()
    for r in out:
        tot[r[4]] += 1
        byt[r[4]] += r[1]
    n, b = len(out), sum(r[1] for r in out)
    print('%-11s %7s %9s' % ('answer', 'count', 'bytes'))
    for k in W.ANSWER_KINDS + ('open',):
        if tot[k]:
            print('%-11s %7d %9d' % (k, tot[k], byt[k]))
    done = n - tot['open']
    print('Windows functions answered: %d of %d (%.1f%%), %.1f%% of the bytes; open %d' % (
        done, n, 100.0 * done / n, 100.0 * (b - byt['open']) / b, tot['open']))
    # the open rows split by whether any coverage run of the original ever reached them (re/names/win-cover.tsv):
    # the ones retail runs are the work list; the ones it never ran in any scenario so far come after
    cov = os.path.join(W.N, 'win-cover.tsv')
    if os.path.exists(cov):
        ran = {W.a8(c[0]) for c in W.rows(cov)}
        o_ran = sum(1 for r in out if r[4] == 'open' and W.a8(r[0]) in ran)
        print('open that retail ran: %d; open that no retail run has reached: %d' % (o_ran, tot['open'] - o_ran))
    owned = sum(1 for r in out if r[2])
    print('with an owner: %d (%d of the open ones)' % (owned, sum(1 for r in out if r[2] and r[4] == 'open')))


def main():
    args = sys.argv[1:]
    rules = W.load_rules()
    if '--check' in args:
        base = W.base()
        a = next(iter(sorted(base)))
        named = W.names()
        d = next((f, l, n, w) for f, l, n, w in W.port_defs() if w and w in named)
        victim = d[3]
        ok = True
        _, e = build(W.load_answers() + [dict(address=a, answer='wired', port='native/src/none.cpp:1 cNo::Such', owner='', role='', evidence='', tool='control')], rules, True)
        ok &= any('does not define' in x for x in e)
        print('control 1 (wired to a function the port does not define): %s' % ('refused' if any('does not define' in x for x in e) else 'ACCEPTED'))
        _, e = build(W.load_answers() + [dict(address=a, answer='wired', port='%s:%d %s' % (d[0], d[1], d[2]), owner='', role='', evidence='', tool='control')], rules, True)
        hit = any('the map pairs with' in x for x in e)
        ok &= hit
        print('control 2 (wired to a port function the map already pairs): %s' % ('refused' if hit else 'ACCEPTED'))
        v = int(victim, 16)
        _, e = build(W.load_answers(), rules + [('not-needed', v - 16, v + 16, 'control')], True)
        hit = any('covers' in x and 'paired' in x for x in e)
        ok &= hit
        print('control 3 (a rule over a function the port is paired with): %s' % ('refused' if hit else 'ACCEPTED'))
        _, e = build(W.load_answers(), rules, True, W.load_owner_rules() + [('not-needed', W.class_of(named[victim]), 'control')])
        hit = any('owner rule' in x and 'paired functions' in x for x in e)
        ok &= hit
        print('control 5 (an owner rule over a class the port has): %s' % ('refused' if hit else 'ACCEPTED'))
        _, e = build(W.load_answers() + [dict(address=victim, answer='not-needed', port='', owner='', role='', evidence='', tool='control')], rules, True)
        hit = any('not one of the functions' in x for x in e)
        ok &= hit
        print('control 4 (an answer for a named function): %s' % ('refused' if hit else 'ACCEPTED'))
        sys.exit(0 if ok else 1)
    out, errors = build(W.load_answers(), rules)
    for e in errors:
        print('REFUSED: ' + e)
    with open(W.LEDGER, 'w', encoding='utf-8') as f:
        f.write('address\tbytes\towner\trole\tanswer\tport function\tevidence\ttool\n')
        for r in out:
            f.write('%s\t%d\t%s\t%s\t%s\t%s\t%s\t%s\n' % r)
    report(out)
    if '--open' in args:
        i = args.index('--open')
        top = int(args[i + 1]) if len(args) > i + 1 and args[i + 1].isdigit() else 30
        g = collections.defaultdict(lambda: [0, 0])
        for r in out:
            if r[4] == 'open':
                g[r[2] or '(no owner yet)'][0] += 1
                g[r[2] or '(no owner yet)'][1] += r[1]
        for k, (n, b) in sorted(g.items(), key=lambda kv: -kv[1][1])[:top]:
            print('  %8d bytes %5d functions  %s' % (b, n, k))
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
