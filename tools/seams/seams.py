#!/usr/bin/env python3
# tools/seams/seams.py [--check] [native/src]: the port's silent seams, where ported code asks the host and a host that never
# answers leaves a default the GOG build does not have (s159: ICityHost::GetUILanguage answered 0, so no city name
# record was ever read). Four kinds, one TSV row each (kind, place, seam, default, detail):
#   default   a virtual with a body in a port interface (I...) that a production class implements without overriding
#             it; for an original class (c...) only an app/ host class that inherits the default counts
#   orphan    a virtual with a body in an I* interface no production class implements at all
#   hook      a std::function member of a hooks/services struct that no production code assigns
#   host      a Set...Host/Install...(...) setter for a host pointer that no production code calls
#   stub      an override in app/ whose whole body is a constant (`{}`, `return 0;`, `return false;`, `return nullptr;`,
#             `return {};`, a literal): the host answers, but with nothing
#   fnptr     a raw function-pointer member (`R (*name)(...)`) that no production code assigns
#   unwired   an SC4_UNWIRED(...) site: a call the port already names as not wired
# Production = every source under native/src but src/tools (dev probes) and src/experimental_host; tests
# (native/scripts/tests) are outside src. A row is a candidate: the phase answers it against the GOG build's function (wired, or default = original).
# A row the GOG decompile proved needs no wiring is listed in tools/seams/answers.tsv (kind, seam, verdict, the Windows
# evidence) and drops out. tools/seams/baseline.tsv lists the rows still open when phase 17 began answering them; it only
# shrinks. --check: exit 1 when a silent row (every kind but unwired) is neither answered nor in the baseline.
import glob, os, re, sys

args = [a for a in sys.argv[1:] if a != "--check"]
check = "--check" in sys.argv[1:]
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(args[0] if args else os.path.join(here, "../../native/src"))
def keys(name):
    out = set()
    path = os.path.join(here, name)
    if os.path.exists(path):
        for line in open(path):
            if line.strip() and not line.startswith("#"):
                kind, seam = line.rstrip("\n").split("\t")[:2]; out.add((kind, seam))
    return out
answered, baseline = keys("answers.tsv"), keys("baseline.tsv")
answered_files = {seam for kind, seam in answered if kind == "unwired-file"}   # every SC4_UNWIRED site of a file at once
# the game's sources: not the dev probes (src/tools) nor the early test host (src/experimental_host)
files = [f for f in glob.glob(root + "/**/*", recursive=True) if f.endswith((".cpp", ".h", ".hpp", ".mm", ".inl"))
         and not re.search(r'/(tools|experimental_host)/', os.path.relpath(f, root).join("//"))
         and not f.endswith(".mm") and "Mac" not in os.path.basename(f)]   # nor the Mac build's files (there is none)
text = {f: open(f, errors="ignore").read() for f in files}
strip = lambda s: re.sub(r'//[^\n]*|/\*.*?\*/', '', s, flags=re.S)
code = {f: strip(t) for f, t in text.items()}
rel = lambda f: os.path.relpath(f, root)

def body_from(s, i):   # s[i-1] == '{': the text up to the matching brace
    depth = 1; j = i
    while j < len(s) and depth:
        c = s[j]; depth += (c == '{') - (c == '}'); j += 1
    return s[i:j]

def classes(s):   # (name, bases, body) of every class/struct definition
    for m in re.finditer(r'\b(?:class|struct)\s+(?:\w+\s+)*?(\w+)\s*(?:final\s*)?(:[^;{]*)?\{', s):
        yield m.group(1), m.group(2) or "", body_from(s, m.end()), m.start()

# every class definition in production code, by name -> [(file, bases, body)]
defs = {}
for f, s in code.items():
    for name, bases, body, _ in classes(s):
        defs.setdefault(name, []).append((f, bases, body))

based = {w for lst in defs.values() for _, b, _ in lst for w in re.findall(r'\w+', b)}   # every name used as a base

_derived = {}
def derived(iface):
    if iface in _derived: return _derived[iface]
    _derived[iface] = _derived_uncached(iface)
    return _derived[iface]

def _derived_uncached(iface):   # production classes naming iface among their bases (directly or through a derived chain)
    out, todo, seen = [], [iface], set()
    while todo:
        b = todo.pop()
        for name, lst in defs.items():
            for f, bases, body in lst:
                if re.search(r'\b' + re.escape(b) + r'\b', bases) and (name, f) not in seen:
                    seen.add((name, f)); out.append((name, f, body)); todo.append(name)
    return out

def overrides(body, name):
    return re.search(r'\b' + re.escape(name) + r'\s*\([^;{]*?\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override|final)\b', body)

COM_PLUMBING = ("QueryInterface", "AddRef", "Release", "RemoveRef", "RefCount", "FinalRelease")
virt = re.compile(r'virtual\s+(?!~)[^;{}()]*?\b(\w+)\s*\(([^()]|\([^()]*\))*\)\s*(?:const\s*)?(?:noexcept\s*)?\{')
rows = []
for f, s in code.items():
    if not f.endswith((".h", ".hpp")): continue
    for cname, bases, body, at in classes(s):
        kids = None
        for m in virt.finditer(body):
            name = m.group(1); dflt = " ".join(body_from(body, m.end())[:-1].split())
            if name in COM_PLUMBING: continue   # reference counting of the port's own adapters
            if kids is None: kids = [k for k in derived(cname) if k[1] != f or True]
            line = s[:at].count("\n") + body[:m.start()].count("\n") + 1
            place = f"{rel(f)}:{line}"
            prod = [k for k in kids if "/scripts/tests/" not in k[1]]
            if not prod:
                if re.match(r'I[A-Z]', cname): rows.append(("orphan", place, f"{cname}::{name}", dflt, "no production implementation"))
                continue
            # a leaf class (no class derives from it) misses the method when neither it nor a class between it and the
            # interface (its bases, same file first) overrides it
            def covered(k, kf, kb, depth=0):
                if overrides(kb, name): return True
                if depth > 6: return False
                for _, kbases, _ in [d for d in defs.get(k, []) if d[0] == kf][:1]:
                    for b in re.findall(r'\b(\w+)\b', kbases):
                        if b == cname: continue
                        for bf, bb, bbody in defs.get(b, []):
                            if covered(b, bf, bbody, depth + 1): return True
                return False
            really = []
            for k, kf, kb in prod:
                if k in based: continue
                if not covered(k, kf, kb): really.append(f"{k} ({rel(kf)})")
            # a generated stub (app/hosts/Stub*, installed first at boot), a null or a default host only matters while no real
            # host implements the interface: the real host's Install... replaces it, and the real host's own misses are listed
            fallback = lambda k: k.startswith(("Stub", "cNull", "Null", "Default"))   # generated stubs, null and default hosts
            if any(not fallback(k) and k not in based for k, _, _ in prod):
                really = [r for r in really if not fallback(r)]
            # an original class (c...) keeps its own defaults by design: only a host class in app/ inheriting one counts
            if not re.match(r'I[A-Z]', cname): really = [r for r in really if "(app/" in r]
            if really: rows.append(("default", place, f"{cname}::{name}", dflt, "not in " + ", ".join(sorted(set(really)))))

# hooks: std::function members of structs; assigned anywhere as `.name =`, `->name =`, `name = [`, `{.name` or in an
# aggregate initializer is hard to see, so a hook also counts as assigned when its name appears as `name =` or `.name`
# outside its own declaration line
allcode = "\n".join(code.values())
for f, s in code.items():
    if not f.endswith((".h", ".hpp")): continue
    for m in re.finditer(r'std::function<[^;]*?>\s+([\w\s,]+?)\s*(?:=\s*[^;]*)?;', s):
        names = [n.strip() for n in m.group(1).split(",") if n.strip()]
        line = s[:m.start()].count("\n") + 1
        for n in names:
            if not re.match(r'^\w+$', n) or n.endswith("_"): continue   # a class's own member, set by its constructor
            assigned = re.search(r'(?:\.|->)\s*' + n + r'\s*=(?!=)|\b' + n + r'\s*=\s*\[|\.' + n + r'\s*=|\b' + n + r'\s*\(\s*\[', allcode.replace(s, "")) \
                or re.search(r'(?:\.|->)\s*' + n + r'\s*=(?!=)', s[:m.start()] + s[m.end():])
            if not assigned: rows.append(("hook", f"{rel(f)}:{line}", n, "", "never assigned"))

# host setters: void SetXHost(...) / InstallXHost declared in a header, never called outside their definition
for f, s in code.items():
    if not f.endswith((".h", ".hpp")): continue
    for m in re.finditer(r'\bvoid\s+((?:Set|Install)\w*(?:Host|Hooks|Services|Api)\w*)\s*\(', s):
        n = m.group(1); line = s[:m.start()].count("\n") + 1
        calls = len(re.findall(r'\b' + n + r'\s*\(', allcode))
        decls = len(re.findall(r'\bvoid\s+(?:\w+::)*' + n + r'\s*\(', allcode))
        if calls - decls <= 0: rows.append(("host", f"{rel(f)}:{line}", n, "", "never called"))

# stubs: overrides in app/ with a constant body
spans_of = {}
const = re.compile(r'^\s*(?:return\s*(?:0|0u|0\.0f?|false|true|nullptr|\{\}|-?\d+[uUlLfF]*|0x[0-9a-fA-F]+[uU]?|"[^"]*")\s*;)?\s*$')
for f, s2 in code.items():
    if "/app/" not in f.replace(os.sep, "/"): continue
    for m in re.finditer(r'(\w+)\s*\([^;{}]*?\)\s*(?:const\s*)?(?:noexcept\s*)?override\s*\{', s2):
        b = body_from(s2, m.end())[:-1]
        if m.group(1) in COM_PLUMBING: continue   # COM plumbing
        if "\n" in b.strip() or not const.match(b): continue
        line = s2[:m.start()].count("\n") + 1
        if f not in spans_of:   # each class or struct body of the file, once
            spans_of[f] = [(name, s2.index("{", at) + 1, s2.index("{", at) + 1 + len(body)) for name, _, body, at in classes(s2)]
        inner = [(start, name) for name, start, end in spans_of[f] if start <= m.start() < end]
        seam = f"{max(inner)[1]}::{m.group(1)}" if inner else m.group(1)   # the innermost one holding the override
        rows.append(("stub", f"{rel(f)}:{line}", seam, " ".join(b.split()), "constant override"))
# raw function-pointer members, never assigned
for f, s2 in code.items():
    if not f.endswith((".h", ".hpp")): continue
    for m in re.finditer(r'^\s*[\w:<>\*\s]+\(\s*\*\s*(\w+)\s*\)\s*\([^;]*\)\s*(?:=\s*nullptr\s*)?;', s2, re.M):
        n = m.group(1); line = s2[:m.start()].count("\n") + 1
        if not re.search(r'(?:\.|->)\s*' + n + r'\s*=(?!=)|\b' + n + r'\s*=\s*[&\w\[]', allcode.replace(s2[m.start():m.end()], "")):
            rows.append(("fnptr", f"{rel(f)}:{line}", n, "", "never assigned"))
# SC4_UNWIRED sites
for f, s2 in text.items():
    for m in re.finditer(r'SC4_UNWIRED\s*\(\s*"([^"]*)"', s2):
        rows.append(("unwired", f"{rel(f)}:{s2[:m.start()].count(chr(10)) + 1}", m.group(1).split(": ")[0][:80], "", m.group(1)[:160]))

seen = set()
for r in sorted(rows):
    if r in seen or (r[0], r[2]) in answered: continue
    if r[0] == "unwired" and r[1].rsplit(":", 1)[0] in answered_files: continue
    seen.add(r); print("\t".join(r))
from collections import Counter
new = sorted({(r[0], r[2]) for r in seen if r[0] != "unwired" and (r[0], r[2]) not in baseline})
print("# " + ", ".join(f"{k} {v}" for k, v in sorted(Counter(r[0] for r in seen).items()))
      + f" ({len(answered)} answered, {len(baseline)} in the baseline, {len(new)} new)", file=sys.stderr)
for kind, seam in new: print(f"# NEW {kind} {seam}", file=sys.stderr)
if check and new: sys.exit(1)
