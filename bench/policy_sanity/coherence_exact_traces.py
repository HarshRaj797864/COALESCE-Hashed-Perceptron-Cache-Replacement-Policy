#!/usr/bin/env python3
"""Writes the tiny 4-core traces of check_coherence_exact.sh. Usage: coherence_exact_traces.py CASE OUTDIR"""
import struct
import sys

REC = struct.Struct('<QBB2B4B2Q4Q')
X = 0x50000000
W = 0x60000000
H = 0x70000000
PAIR = 0x08000000
SWEEP = 32768
SHIFT = 4_000_000


def accesses(case):
    acc = {c: {} for c in range(4)}
    if case == 'order':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            for p in range(4):
                acc[(p + j) % 4][lead + (4 * j + p) * G] = (X + j * 64, p in (1, 3))
        n = lead + R * 4 * G + 20000
        return n, n + 300_000, acc
    if case == 'forward':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            acc[j % 4][lead + j * G] = (X + j * 64, True)
            acc[j % 4][lead + j * G + 4] = (X + j * 64, True)
        n = lead + R * G + 20000
        return n, n + 300_000, acc
    if case == 'upgrade':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            a, b = j % 4, (j + 1) % 4
            for p, (c, rmw) in enumerate(((a, False), (b, False), (a, True), (b, False), (a, True))):
                acc[c][lead + (5 * j + p) * G] = (X + j * 64, rmw)
        n = lead + R * 5 * G + 20000
        return n, n + 300_000, acc
    if case == 'upgrade_l2':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            a, b = j % 4, (j + 1) % 4
            base = lead + 4 * j * G
            acc[a][base] = (X + j * 64, False)
            acc[b][base + G] = (X + j * 64, False)
            for k in range(10):
                acc[a][base + 2 * G + 50 * k] = (H + ((k + 1) << 12) + j * 64, False)
            acc[a][base + 3 * G] = (X + j * 64, True)
        n = lead + R * 4 * G + 20000
        return n, n + 300_000, acc
    if case == 'storm':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            for c in range(4):
                acc[c][lead + j * G] = (X + j * 64, True)
        n = lead + R * G + 20000
        return n, n + 300_000, acc
    if case == 'pingpong':
        R, G, lead = 50, 20000, 20000
        for j in range(R):
            a, b = j % 2, 1 - j % 2
            for p in range(4):
                acc[a if p % 2 == 0 else b][lead + (4 * j + p) * G] = (X + j * 64, True)
        n = lead + R * 4 * G + 20000
        return n, n + 300_000, acc
    if case in ('wb_control', 'wb_evict'):
        R, rnd, b_at = 4, 4_200_000, 4_000_000
        pro = SWEEP + 100_000
        for pair in (0, 1):
            off, c0, t0 = pair * PAIR, 2 * pair, pair * SHIFT
            for c in (c0, c0 + 1):
                for i in range(SWEEP):
                    acc[c][t0 + i] = (W + off + i * 64, False)
            for j in range(R):
                a, b = c0 + j % 2, c0 + 1 - j % 2
                base = t0 + pro + j * rnd
                acc[a][base] = (X + off + j * 64, True)
                if case == 'wb_evict':
                    for i in range(SWEEP):
                        acc[a][base + 1 + i] = (W + off + i * 64, False)
                acc[b][base + b_at] = (X + off + j * 64, True)
        n = SHIFT + pro + R * rnd + 20000
        return n, n + 4_000_000, acc
    if case == 'silent_own':
        R, rnd, b_at = 2, 8_400_000, 8_000_000
        pro = SWEEP + 100_000
        for pair in (0, 1):
            off, c0, t0 = pair * PAIR, 2 * pair, pair * SHIFT
            for c in (c0, c0 + 1):
                for i in range(SWEEP):
                    acc[c][t0 + i] = (W + off + i * 64, False)
            for j in range(R):
                a, b = c0 + j % 2, c0 + 1 - j % 2
                base = t0 + pro + j * rnd
                x = X + off + j * 64
                acc[a][base] = (x, True)
                for k in range(10):
                    acc[a][base + 20000 + 50 * k] = (H + off + ((k + 1) << 12) + j * 64, False)
                acc[a][base + 40000] = (x, False)
                p = base + 60000
                for i in range(SWEEP):
                    acc[a][p] = (W + off + i * 64, False); p += 1
                    if i % 32 == 31:
                        acc[a][p] = (x, False); p += 1
                acc[a][p + 100_000] = (x, True)
                if j == 0:
                    acc[b][base + b_at] = (x, True)
        n = SHIFT + pro + R * rnd + 20000
        return n, n + 4_000_000, acc
    if case in ('offchip', 'offchip_control'):
        R, rnd, b_at, shift, sweep = 2, 17_000_000, 16_000_000, 8_000_000, 65536
        pro = sweep + 100_000
        for pair in (0, 1):
            off, c0, t0 = pair * PAIR, 2 * pair, pair * shift
            for c in (c0, c0 + 1):
                for i in range(sweep):
                    acc[c][t0 + i] = (W + off + i * 64, False)
            for j in range(R):
                a, b = c0 + j % 2, c0 + 1 - j % 2
                base = t0 + pro + j * rnd
                acc[a][base] = (X + off + j * 64, False)
                if case == 'offchip':
                    for i in range(sweep):
                        acc[a][base + 1 + i] = (W + off + i * 64, False)
                acc[b][base + b_at] = (X + off + j * 64, True)
        n = shift + pro + R * rnd + 20000
        return n, n + 4_000_000, acc
    if case in ('llc_out', 'llc_out_reread', 'llc_out_store'):
        R, rnd, shift, sweep = 2, 28_000_000, 8_000_000, 65536
        sw_at, late, b_at = 1_000_000, 26_000_000, 27_000_000
        pro = sweep + 100_000
        for pair in ((0,) if case == 'llc_out_store' else (0, 1)):
            off, c0, t0 = pair * PAIR, 2 * pair, pair * shift
            for c in (c0, c0 + 1):
                for i in range(sweep):
                    acc[c][t0 + i] = (W + off + i * 64, False)
            for j in range(R):
                a, b = c0, c0 + 1
                base = t0 + pro + j * rnd
                x = X + off + j * 64
                acc[a][base] = (x, False)
                if case == 'llc_out_store':
                    acc[b][base + 100_000] = (x, False)
                for i in range(sweep):
                    acc[b][base + sw_at + i] = (W + off + i * 64, False)
                if case == 'llc_out_store':
                    acc[b][base + sw_at + sweep + 100_000] = (x, False)
                    acc[a][base + late] = (x, True)
                else:
                    if case == 'llc_out_reread':
                        acc[a][base + late] = (x, False)
                    acc[b][base + b_at] = (x, True)
        n = shift + pro + R * rnd + 20000
        return n, n + 24_000_000, acc
    if case in ('sync_pingpong', 'sync_pingpong_nosync', 'sync_barrier', 'sync_barrier_nosync', 'sync_storepp', 'sync_storepp_nosync',
                'sync_barrier2'):
        return sync_accesses(case)
    if case in ('mx_handover', 'mx_excl', 'mx_cond', 'mx_lockword'):
        return mx_accesses(case)
    sys.exit(f"unknown case {case!r}")


SYNC_MAGIC = 0x53594E4353594E43
SYNC = {}
MUTEX = 0x7F000040


def sync_accesses(case):
    acc = {c: {} for c in range(4)}
    SYNC.clear()
    for c in range(4):
        SYNC[c] = {}
    seq = [0]
    def rel_id(core):
        seq[0] += 1
        return (seq[0] << 8) | core
    keep = not case.endswith('_nosync')
    R, lead = 50, 20000
    pos = {c: lead for c in range(4)}
    if case.startswith('sync_pingpong') or case.startswith('sync_storepp'):
        kind = 'st' if case.startswith('sync_storepp') else True
        for j in range(R):
            a, b = j % 2, 1 - j % 2
            last = None
            for turn in range(4):
                c = a if turn % 2 == 0 else b
                i = pos[c]
                if last is not None and keep:
                    SYNC[c][i] = (0, last, 2); i += 1
                acc[c][i] = (X + j * 64, kind); i += 1
                rid = rel_id(c)
                if keep:
                    SYNC[c][i] = (rid, 0, 1); i += 1
                last = rid
                pos[c] = i + 2
        n = max(pos.values()) + 20000
    else:
        for j in range(R):
            w, nx = j % 4, (j + 1) % 4
            start = max(pos.values())
            for c in range(4):
                pos[c] = start
            pos[w] += 30000
            acc[w][pos[w]] = (X + j * 64, False); pos[w] += 1
            arrivals = {}
            for c in sorted(range(4), key=lambda c: c == w):
                arrivals[c] = rel_id(c)
            for c in range(4):
                if keep:
                    SYNC[c][pos[c]] = (arrivals[c], 0, 1); pos[c] += 1
                    SYNC[c][pos[c]] = (0, arrivals[w], 2); pos[c] += 1
            if case == 'sync_barrier2':
                again = {}
                for c in sorted(range(4), key=lambda c: c == w):
                    again[c] = rel_id(c)
                for c in range(4):
                    SYNC[c][pos[c]] = (again[c], 0, 1); pos[c] += 1
                    SYNC[c][pos[c]] = (0, again[w], 2); pos[c] += 1
            acc[nx][pos[nx]] = (X + j * 64, True); pos[nx] += 1
            for c in range(4):
                pos[c] += 100
        n = max(pos.values()) + 20000
    return n, n + 300_000, acc


def mx_accesses(case):
    acc = {c: {} for c in range(4)}
    SYNC.clear()
    for c in range(4):
        SYNC[c] = {}
    seq = [0]
    def rel_id(core):
        seq[0] += 1
        return (seq[0] << 8) | core
    R, lead = 50, 20000
    pos = {c: lead for c in range(4)}
    if case == 'mx_handover':
        A, B = 0, 1
        pos[B] += 1_000_000
        last = 0
        for j in range(R):
            for turn in range(4):
                c = A if turn % 2 == 0 else B
                i = pos[c]
                SYNC[c][i] = (0, last, 2, MUTEX, 0); i += 1
                acc[c][i] = (X + j * 64, True); i += 1
                last = rel_id(c)
                SYNC[c][i] = (last, 0, 1, MUTEX, 0); i += 1
                pos[c] = i + 2
    elif case == 'mx_excl':
        Y, last = X, 0
        for k in range(4 * R):
            c = k % 4
            i = pos[c]
            SYNC[c][i] = (0, last, 2, MUTEX, 0)
            acc[c][i + 1] = (Y, True)
            acc[c][i + 2 + 3000] = (Y, True)
            last = rel_id(c)
            SYNC[c][i + 3 + 3000] = (last, 0, 1, MUTEX, 0)
            pos[c] = i + 4 + 3000 + 10
    elif case == 'mx_lockword':
        A, B = 0, 1
        pos[B] += 15000
        last = 0
        for k in range(2 * R):
            c = A if k % 2 == 0 else B
            i = pos[c]
            SYNC[c][i] = (0, last, 2, MUTEX, 0)
            acc[c][i + 1] = (MUTEX, True)
            acc[c][i + 2 + 30000] = (MUTEX, True)
            last = rel_id(c)
            SYNC[c][i + 3 + 30000] = (last, 0, 1, MUTEX, 0)
            pos[c] = i + 4 + 30000 + 10000
    else:
        last, last_cond = 0, False
        for j in range(R):
            L, waiters = j % 4, [(j + 1) % 4, (j + 2) % 4, (j + 3) % 4]
            start = max(pos.values())
            for c in range(4):
                pos[c] = start
            cond_rel = {}
            for w in waiters:
                pos[w] += 30000
                acc[w][pos[w]] = (X + j * 64, False); pos[w] += 1
                SYNC[w][pos[w]] = (0, last, 2, MUTEX, 1 if (last and last_cond) else 0); pos[w] += 1
                cond_rel[w] = rel_id(w)
                last, last_cond = cond_rel[w], True
            pos[L] += 10
            SYNC[L][pos[L]] = (0, last, 2, MUTEX, 1 if (last and last_cond) else 0); pos[L] += 1
            bcast = rel_id(L)
            SYNC[L][pos[L]] = (bcast, 0, 1); pos[L] += 1
            unlock = rel_id(L)
            last, last_cond = unlock, False
            SYNC[L][pos[L]] = (unlock, 0, 1, MUTEX, 0); pos[L] += 1
            acc[L][pos[L]] = (X + j * 64, True); pos[L] += 1
            for w in waiters:
                SYNC[w][pos[w]] = (cond_rel[w], 0, 1, MUTEX, 0); pos[w] += 1
                SYNC[w][pos[w]] = (0, bcast, 2); pos[w] += 1
                w2 = 0 if last == cond_rel[w] else last
                SYNC[w][pos[w]] = (0, w2, 2, MUTEX, 1 if (w2 and last_cond) else 0); pos[w] += 1
                u = rel_id(w)
                last, last_cond = u, False
                SYNC[w][pos[w]] = (u, 0, 1, MUTEX, 0); pos[w] += 1
            for c in range(4):
                pos[c] += 100
    n = max(pos.values()) + 20000
    return n, n + (2_000_000 if case in ('mx_handover', 'mx_lockword') else 300_000), acc


def main():
    case, out = sys.argv[1], sys.argv[2]
    n_sim, n, acc = accesses(case)
    period = b''.join(REC.pack(0x400000 + 4 * k, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) for k in range(64))
    big = period * 4096

    def alu_run(f, i0, i1):
        head = min(i1 - i0, (-i0) % 64)
        f.write(period[(i0 % 64) * 64:(i0 % 64 + head) * 64])
        i0 += head
        while i1 - i0 >= 64:
            k = min((i1 - i0) // 64, 4096)
            f.write(big[:k * 64 * 64])
            i0 += k * 64
        f.write(period[:(i1 - i0) * 64])

    for c in range(4):
        with open(f'{out}/{case}{c}.champsimtrace', 'wb') as f:
            sy = SYNC.get(c, {})
            if any(SYNC.values()):
                rels = sorted(v[0] for v in sy.values() if v[0])
                base = rels[0] if rels else ((1 << 40) << 8) | c
                f.write(REC.pack(0x400000, 0, 0, 0, 0, 0, 0, 0, 0, base, SYNC_MAGIC, 0, 3, 0, 0))
            at = 0
            for i in sorted(set(acc[c]) | set(sy)):
                alu_run(f, at, i)
                if i in sy:
                    rid, wid, kind = sy[i][:3]
                    mtx, ordf = (sy[i][3], sy[i][4]) if len(sy[i]) > 3 else (0, 0)
                    f.write(REC.pack(0x400000 + 4 * (i % 64), 0, 0, 0, 0, 0, 0, 0, 0, rid, SYNC_MAGIC, wid, kind, mtx, ordf))
                else:
                    addr, rmw = acc[c][i]
                    if rmw == 'st':
                        f.write(REC.pack(0x400000 + 4 * (i % 64), 0, 0, 0, 0, 0, 0, 0, 0, addr, 0, 0, 0, 0, 0))
                    else:
                        f.write(REC.pack(0x400000 + 4 * (i % 64), 0, 0, 0, 0, 0, 0, 0, 0, addr if rmw else 0, 0, addr, 0, 0, 0))
                at = i + 1
            alu_run(f, at, n)
    print(n_sim)


if __name__ == '__main__':
    main()
