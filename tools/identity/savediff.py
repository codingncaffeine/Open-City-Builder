#!/usr/bin/env python3
# tools/identity/savediff.py A.sc4 B.sc4 [--ignore TYPE[,TYPE...]] [--names FILE] [--packed]
# Compares two saved cities record by record (a save is a packed file of records keyed type/group/instance). Prints every
# record that is in only one file or whose bytes differ, with the first differing offset of the unpacked bytes, and ends
# with "identical" (exit 0) or "N records differ" (exit 1). The header's dates and the index layout are not compared.
# --ignore: record types (hex) that are left out; --names: lines "TYPEHEX NAME" used to name the records.
# --packed: the records are compared as stored (packed records stay packed), so a difference in the packing shows too.
import struct, sys

DIR = 0xE86B1EEF


def unpack(data):
    """The packed-record format (RefPack): 4 bytes packed size, 0x10FB, 3 bytes unpacked size, then the control stream."""
    if len(data) < 9 or data[4:6] != b'\x10\xfb':
        return data
    size = (data[6] << 16) | (data[7] << 8) | data[8]
    out = bytearray()
    i = 9
    while i < len(data) and len(out) < size:
        c = data[i]
        if c < 0x80:
            b1 = data[i + 1]; i += 2
            plain, count, offset = c & 3, ((c & 0x1c) >> 2) + 3, ((c & 0x60) << 3) + b1 + 1
        elif c < 0xc0:
            b1, b2 = data[i + 1], data[i + 2]; i += 3
            plain, count, offset = b1 >> 6, (c & 0x3f) + 4, ((b1 & 0x3f) << 8) + b2 + 1
        elif c < 0xe0:
            b1, b2, b3 = data[i + 1], data[i + 2], data[i + 3]; i += 4
            plain, count, offset = c & 3, ((c & 0x0c) << 6) + b3 + 5, ((c & 0x10) << 12) + (b1 << 8) + b2 + 1
        elif c < 0xfc:
            plain, count, offset = ((c & 0x1f) << 2) + 4, 0, 0; i += 1
        else:
            plain, count, offset = c & 3, 0, 0; i += 1
        out += data[i:i + plain]; i += plain
        for _ in range(count):
            out.append(out[-offset])
    return bytes(out)


def load(path, packed_bytes=False):
    d = open(path, 'rb').read()
    if d[:4] != b'DBPF':
        sys.exit('%s: not a packed file' % path)
    count, index, size = struct.unpack_from('<III', d, 0x24)
    step = size // count if count else 20
    records, packed = {}, set()
    for k in range(count):
        t, g, i, o, s = struct.unpack_from('<IIIII', d, index + k * step)
        if t == DIR:
            for j in range(s // 16):
                packed.add(struct.unpack_from('<III', d, o + j * 16))
            continue
        records[(t, g, i)] = d[o:o + s]
    return {k: (unpack(v) if k in packed and not packed_bytes else v) for k, v in records.items()}



def main():
    args = sys.argv[1:]
    ignore, names = set(), {}
    stored = '--packed' in args
    args = [x for x in args if x != '--packed']
    while len(args) > 2:
        if args[2] == '--ignore':
            ignore |= {int(x, 16) for x in args[3].split(',')}
        elif args[2] == '--names':
            for line in open(args[3]):
                p = line.split(None, 1)
                if len(p) == 2: names[int(p[0], 16)] = p[1].strip()
        else:
            sys.exit('usage: savediff.py A B [--ignore TYPES] [--names FILE] [--packed]')
        del args[2:4]
    a, b = load(args[0], stored), load(args[1], stored)
    bad = 0
    for key in sorted(set(a) | set(b)):
        if key[0] in ignore:
            continue
        label = '%08x %08x %08x %s' % (key + (names.get(key[0], ''),))
        if key not in a or key not in b:
            bad += 1
            print('only in %s: %s' % ('A' if key in a else 'B', label))
        elif a[key] != b[key]:
            bad += 1
            x, y = a[key], b[key]
            first = next((n for n in range(min(len(x), len(y))) if x[n] != y[n]), min(len(x), len(y)))
            differing = sum(1 for n in range(min(len(x), len(y))) if x[n] != y[n]) + abs(len(x) - len(y))
            print('differs: %s sizes %d / %d, first at %d, %d bytes differ' % (label, len(x), len(y), first, differing))
    print('%d records in A, %d in B, %d ignored types' % (len(a), len(b), len(ignore)))
    print('identical' if bad == 0 else '%d records differ' % bad)
    sys.exit(0 if bad == 0 else 1)


if __name__ == '__main__':
    main()
