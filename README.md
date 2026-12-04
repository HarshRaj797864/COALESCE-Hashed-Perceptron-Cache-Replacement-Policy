# COALESCE: a multi-threaded, coherence-aware ChampSim

[ChampSim](https://github.com/ChampSim/ChampSim) is a trace-driven simulator
widely used for cache replacement and prefetching research. By design it
models **multi-programmed** workloads: each core runs its own trace in its own
address space, so no two cores ever touch the same cache line. A multi-core
experiment in stock ChampSim therefore measures cores that compete for cache
space but never share data.

This repository extends ChampSim so that **the threads of one parallel program
share memory, keep their private caches coherent, and replay their
synchronisation**. Stock behaviour stays available: `--regime private` is the
unmodified simulator.

It also contains **COALESCE** (Coherence-Observant Adaptive Learning for
System-wide Cache Efficiency), a coherence-aware perceptron LLC replacement
policy, and faithful ports of Hawkeye and Mockingjay.

## What the extension adds

Built on ChampSim `develop`. Paths are under `simulator/`.

| Feature | What it does | Where | Setting |
|---|---|---|---|
| **Shared virtual memory** | Cores running threads of one program share one address space: the same virtual address maps to the same physical page on every core. | `src/vmem.cc`, `inc/vmem.h` | `--regime shared` (`private` = stock ChampSim) |
| **Coherence state on cache blocks** | Every block carries a MESI state, a sharer mask and the PC that allocated it. | `inc/block.h`, `src/cache.cc` | always on |
| **Sharer directory** | Tracks which cores hold each line, whether or not the (non-inclusive) LLC still holds it. | `src/sharer_directory.cc` | the shared regime |
| **Coherent private caches** | Level 1: a store miss (RFO) accepted at the LLC invalidates the other cores' private copies. Level 2: also the upgrade, where a store that hits a private copy takes ownership when another core holds the line. | `src/cache.cc` | `--private-coherence 0\|1\|2` (default 0; use 2) |
| **Atomics as ownership requests** | The load half of a read-modify-write (`lock cmpxchg`, `xchg`, ...) is issued as an ownership request, as hardware and gem5 do. | `src/ooo_cpu.cc` | on (`--rmw-as-rfo 0` for upstream's behaviour) |
| **Synchronised replay** | The tracer records each pthread mutex, condition variable, barrier and thread creation. On replay a core waits at a recorded event until the event it depends on has happened; a release is a fence, and a barrier departure waits for every arrival. A mutex stays exclusive, and which waiting thread gets it next is decided by simulated timing. | `src/sync_replay.cc`, `inc/sync_replay.h` | traces with sync records; `--sync-mutex-order timing\|recorded` |
| **Lock-word requests** | A core waiting for a mutex another core holds issues one ownership request for the lock word, as a waiting thread does on real hardware. | `src/ooo_cpu.cc` | `--sync-lock-word request` (default `none`) |
| **Invalidation latency** | An optional delay on each invalidation. | `src/cache.cc` | `--coherence-latency N` (default 0) |
| **Multi-threaded Pin tracer** | One trace per thread, with sync records; skip and length per thread; CPUID answered from a file. | `tracer/pin/champsim_tracer.cpp` | `-sync 1`, `-skip_instr`, `-max_instr`, `-cpuid FILE`, `-start0` |

Every log prints coherence counters: invalidations, ownership events that find
another core, upgrades, and a self-check that must read 0. Records-only views
that apply gem5's MESI_Three_Level rules for when a core stops being listed as
a holder are printed beside them, for comparison with gem5.

## Replacement policies

`lru`, `srrip`, `drrip`, `ship` and `random` are upstream's code. Added here:

| Policy | |
|---|---|
| `hawkeye` | Jain and Lin, ISCA 2016; ported from the authors' CRC2 artifact |
| `mockingjay` | Shah, Jain and Lin, HPCA 2022; ported from the authors' artifact |
| `srrip_pub` | SRRIP with the published insertion (RRPV 2 on a fill); upstream's `srrip` inserts at RRPV 3 |
| `srrip_bias` | SRRIP whose victim selection favours keeping MODIFIED lines and lines with two or more sharers |
| `coalesce` | two hashed-perceptron tables on the allocating PC, combined with the line's MESI state and sharer count |
| `coalesce_no_mesi`, `coalesce_no_sharer` | COALESCE with one feature removed (ablations) |

## Building

Requirements: Linux, GCC 10+, Make, Python 3, and the packages in
`simulator/vcpkg.json` (CLI11, nlohmann-json, fmt, bzip2, liblzma, zlib, Catch2),
installed through vcpkg.

```bash
cd simulator
git clone https://github.com/microsoft/vcpkg.git
vcpkg/bootstrap-vcpkg.sh
vcpkg/vcpkg install
make -j"$(nproc)"                  # -> bin/champsim, with every policy built in
```

There is one binary; the policy, core count and coherence settings come from a
configuration file written by `scripts/make_config.py`.

## Running

```bash
cd simulator
# 4 cores, threads sharing memory, coherent private caches (level 2), LRU
scripts/make_config.py --policy lru --cores 4 --regime shared \
  --private-coherence 2 --sync-lock-word request -o cfg.json

bin/champsim --config cfg.json \
  --warmup-instructions 50000000 --simulation-instructions 100000000 \
  traces/ocean4/raw0.champsimtrace.xz traces/ocean4/raw1.champsimtrace.xz \
  traces/ocean4/raw2.champsimtrace.xz traces/ocean4/raw3.champsimtrace.xz
```

Other options: `--llc-per-core-mb N` (scale the LLC with the core count),
`--llc-mshr N`, `--coherence-latency N`, `--sync-mutex-order recorded`;
`scripts/make_config.py --help` lists them all.

Points that are easy to get wrong:
- **Give each core a different thread of one parallel run.** Never repeat a
  trace across cores: duplicated traces alias by construction and manufacture
  sharing.
- **A shared run must show sharing.** It prints non-zero `VMEM ALIASED FILLS`
  and `LLC COHERENCE INVALIDATIONS`; a private run prints zero invalidations.
- **Multi-core logs print the cache statistics twice.** Read the "Region of
  Interest" block; summing the whole log doubles every LLC counter.
- **A trace shorter than warm-up plus simulation silently restarts from its
  beginning.** Check that the log never says `Reached end of trace`.

## Tracing a multi-threaded program

The tracer needs Intel Pin (tested with 3.31).

```bash
cd simulator/tracer/pin
make PIN_ROOT=/path/to/pin obj-intel64/champsim_tracer.so
/path/to/pin/pin -t obj-intel64/champsim_tracer.so -o raw -sync 1 -max_instr 215000000 -- ./OCEAN -n514 -p4
# -> raw0.champsimtrace (the main thread), raw1.champsimtrace, ... one per thread
```

- `-sync 1` writes the synchronisation records the replay needs. Without them
  the threads run free and drift apart by millions of instructions.
- `-skip_instr` skips a serial set-up phase; `-cpuid FILE` makes the traced
  program see another CPU (for example gem5's), so glibc picks the same
  routines.

## Checks

```bash
bench/policy_sanity/check_include_path.sh      # headers come from this tree
bench/policy_sanity/check_fill_hook.sh         # every policy is told about fills
bench/policy_sanity/check_signatures.sh        # every find_victim is actually called
bench/policy_sanity/check_coherence_exact.sh   # coherence counters hit hand-computed counts, levels 0-2
```

`check_coherence_exact.sh` runs tiny traces whose coherence events can be
counted by hand (ping-pong, upgrades, write-backs, barriers, mutex hand-overs,
condition variables) and requires every counter to match exactly. It takes
about 25 minutes on 12 cores and about 16 GB of temporary space.

`bench/coherence_micro.c` and `bench/mutex_micro.c` are real 4-thread programs
with hand-known counts; `bench/micro_champsim.sh` traces them with Pin and runs
them through ChampSim.

## Repository layout

```
simulator/                 ChampSim with the extension (build here)
  src/, inc/               core, caches, shared memory, sharer directory, synchronised replay
  replacement/             replacement policies
  scripts/make_config.py   writes run configurations
  tracer/pin/              the multi-threaded Pin tracer
bench/                     the micro programs and the checks
```

## Credits and licence

**Author:** Harsh Raj, IIIT Sri City. **Advisor:** Dr. Bheemappa Halavar.
B.Tech project, IIIT Sri City.

The simulator is derived from [ChampSim](https://github.com/ChampSim/ChampSim)
(Apache License 2.0, see `simulator/LICENSE`). Hawkeye and Mockingjay are ports
of their authors' published code. No separate licence has yet been chosen for
the rest of this repository.
