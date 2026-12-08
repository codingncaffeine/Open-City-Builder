#!/usr/bin/env python3
"""tools/leak/judge.py LOG TRIPS: the verdict of a city -> region trip run (tools/leak/trips.sh, gate kit s142g_trips).

Reads the `live: regionN` rows (scenario verb `live`), prints one row per trip and the verdict. From the first trip's
return on (trip 1 may load caches that stay) no live count may grow. Exit 0 = no count grew, 1 = a leak, 2 = too few rows.
The memory column is for reading only (the allocator keeps freed pages)."""
import sys

log, trips = sys.argv[1], int(sys.argv[2])
rows = []
for line in open(log, errors='replace'):
    if line.startswith('live: region'):
        fields = line.split()
        rows.append((fields[1], dict(f.split('=', 1) for f in fields[2:])))
if len(rows) != trips + 1 or trips < 2:
    print('leak trips: %d of %d region rows' % (len(rows), trips + 1))
    sys.exit(2)
names = sorted({k for _, r in rows for k in r if k != 'rss_mb'})
print('%-8s %8s ' % ('after', 'rss_mb') + ' '.join('%12s' % n[:12] for n in names))
for label, r in rows:
    print('%-8s %8s ' % (label, r.get('rss_mb', '?')) + ' '.join('%12s' % r.get(n, '0') for n in names))
base, last = rows[1][1], rows[-1][1]
leaks = []
for n in names:
    grew = int(last.get(n, 0)) - int(base.get(n, 0))
    if grew > 0: leaks.append('%s +%d over %d trips' % (n, grew, trips - 1))
rss = (int(last['rss_mb']) - int(base['rss_mb'])) / max(1, trips - 1)
print('memory: %+.0f MB per trip after the first' % rss)
if leaks:
    print('LEAK: ' + '; '.join(leaks))
    sys.exit(1)
print('no leak: every count is back where it was after the first trip')
