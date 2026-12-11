#!/usr/bin/env python3
# tools/seams/prune.py SCAN.tsv: drops from tools/seams/baseline.tsv every row the scan no longer reports (wired or answered).
import os, sys
here = os.path.dirname(os.path.abspath(__file__))
present = {tuple(l.split("\t")[0:3:2]) for l in open(sys.argv[1]).read().split("\n") if l and not l.startswith("unwired")}
path = os.path.join(here, "baseline.tsv")
lines = open(path).read().split("\n")
out = [l for l in lines if l and (l.startswith("#") or tuple(l.split("\t")[:2]) in present)]
open(path, "w").write("\n".join(out) + "\n")
print(f"baseline {len([l for l in lines if l and not l.startswith('#')])} -> {len([l for l in out if not l.startswith('#')])}")
