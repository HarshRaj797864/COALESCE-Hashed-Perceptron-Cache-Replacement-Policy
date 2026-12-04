#!/usr/bin/env python3
"""Cuts coherence_micro's Pin traces at its start markers. Usage: micro_trim.py RUN_STDOUT TRACE_PREFIX OUTDIR [NT]"""
import re
import sys

import numpy as np

REC = 64
SYNC_MAGIC = 0x53594E4353594E43
DT = np.dtype([('ip', '<u8'), ('br', 'u1'), ('tk', 'u1'), ('dr', 'u1', 2), ('sr', 'u1', 4), ('dm', '<u8', 2), ('sm', '<u8', 4)])
assert DT.itemsize == REC


def first_store_in(path, lo, hi):
    a = np.memmap(path, dtype=DT, mode='r')
    found = (None, None)
    step = 1 << 22
    for s in range(0, len(a), step):
        dm = a['dm'][s:s + step]
        hit = ((dm >= lo) & (dm < hi)).any(axis=1)
        if hit.any():
            i = int(np.argmax(hit))
            addr = int(dm[i][(dm[i] >= lo) & (dm[i] < hi)][0])
            found = (s + i, (addr - lo) // 64)
            break
    return found, len(a)


def main():
    out_txt, prefix, outdir = sys.argv[1:4]
    nt = int(sys.argv[4]) if len(sys.argv) > 4 else 4
    m = re.search(r'start_mark (0x[0-9a-f]+) end_mark (0x[0-9a-f]+)', open(out_txt).read())
    if not m:
        sys.exit('no marker addresses in ' + out_txt)
    sm, em = int(m.group(1), 16), int(m.group(2), 16)
    starts, ends, lens = {}, {}, {}
    for k in range(nt):
        path = f'{prefix}{k}.champsimtrace'
        (si, st), n = first_store_in(path, sm, sm + nt * 64)
        if si is None:
            sys.exit(f'{path}: no store to start_mark')
        a = np.memmap(path, dtype=DT, mode='r')
        (ei, et), _ = first_store_in(path, em, em + nt * 64)
        if ei is None or et != st:
            sys.exit(f'{path}: end_mark missing or of another thread ({et} vs {st})')
        starts[st], ends[st], lens[st] = si, ei, n
        with open(f'{outdir}/t{st}.champsimtrace', 'wb') as f:
            sync = a['dm'][:, 1] == SYNC_MAGIC
            if sync.any():
                tid = k
                rel = np.nonzero(sync[si:] & (a['sm'][si:, 1] == 1))[0]
                base = int(a['dm'][si + rel[0], 0]) if len(rel) else (((1 << 40) << 8) | tid)
                rec = np.zeros(1, dtype=DT)
                rec['ip'] = a['ip'][si]
                rec['dm'][0, 0] = base
                rec['dm'][0, 1] = SYNC_MAGIC
                rec['sm'][0, 1] = 3
                rec.tofile(f)
            np.asarray(a[si:]).tofile(f)
        print(f'thread {st}: trace {path}, start_mark at record {si:,}, end_mark at {ei:,} '
              f'({ei - si:,} after the start), {n - si:,} records kept')
    if sorted(starts) != list(range(nt)):
        sys.exit(f'threads found: {sorted(starts)}')
    span = max(ends[t] - starts[t] for t in starts)
    tail = min(lens[t] - starts[t] for t in starts) - span
    print(f'SIMULATE {span + 1000}  (longest start-to-end {span:,}; shortest tail beyond it {tail:,} records)')


if __name__ == '__main__':
    main()
