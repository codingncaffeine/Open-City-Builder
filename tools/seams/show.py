#!/usr/bin/env python3
# tools/seams/show.py SCAN.tsv PATTERN: each open row whose place matches PATTERN, with the stub line and the interface
# declaration (plus the comment lines above it) it overrides, for answering rows from their documented original call.
import glob, os, re, sys
root = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../native/src"))
headers = {f: open(f, errors="ignore").read().split("\n") for f in glob.glob(root + "/**/*.h", recursive=True) if "/tools/" not in os.path.relpath(f, root).join("//")}
for line in open(sys.argv[1]):
    r = line.rstrip("\n").split("\t")
    if r[0] == "unwired" or not re.search(sys.argv[2], r[1]): continue
    f, n = r[1].rsplit(":", 1)
    src = open(os.path.join(root, f), errors="ignore").read().split("\n")
    method = r[2].split("::")[-1]
    print(f"== {r[0]} {r[2]}  ({r[1]})\n   {src[int(n) - 1].strip()[:200]}")
    for h, lines in headers.items():
        for i, l in enumerate(lines):
            if re.search(r"virtual[^;(]*\b" + re.escape(method) + r"\s*\(", l) and "override" not in l:
                k = i
                while k > 0 and lines[k - 1].strip().startswith("//"): k -= 1
                for c in lines[k:i + 1]: print("   | " + c.strip()[:200])
                print(f"   ({os.path.relpath(h, root)}:{i + 1})")
