#!/usr/bin/env python3
"""Writes a ChampSim JSON configuration: policy, cores, memory regime (shared or private), coherence and sync-replay options."""
import argparse
import json
import sys

POLICIES = [
    "coalesce", "coalesce_no_mesi", "coalesce_no_sharer",
    "lru", "srrip", "srrip_pub", "drrip", "ship", "hawkeye", "mockingjay", "srrip_bias", "random",
]


def _physical_memory_bytes(cores: int) -> int:
    return 4 * 1024**3 if cores <= 4 else 16 * 1024**3


def _llc_sets(cores: int, per_core_mb: float | None) -> int:
    total_mb = 2.0 if per_core_mb is None else per_core_mb * cores
    sets = int(total_mb * 1024 * 1024) // (16 * 64)
    if sets & (sets - 1):
        raise SystemExit(f"LLC of {total_mb} MB gives {sets} sets, which is not a power of two")
    return sets


def build(policy: str, cores: int, regime: str, llc_per_core_mb: float | None = None,
          private_coherence: int = 0, coherence_latency: int = 0, sync_mutex_order: str | None = None,
          llc_mshr: int | None = None, rmw_as_rfo: int | None = None, sync_lock_word: str | None = None,
          sync_lead_limit: int | None = None) -> dict:
    if coherence_latency and private_coherence != 2:
        raise SystemExit("--coherence-latency needs --private-coherence 2")
    lvl1 = {"sets": 64, "ways": 8, "rq_size": 64, "wq_size": 64, "pq_size": 32,
            "mshr_size": 8, "latency": 4, "prefetcher": "no", "replacement": "lru"}
    return {
        "num_cores": cores,
        "block_size": 64,
        "page_size": 4096,
        "heartbeat_frequency": 10000000,
        "L1I": dict(lvl1),
        "L1D": dict(lvl1),
        "L2C": {"sets": 1024, "ways": 8, "rq_size": 32, "wq_size": 32, "pq_size": 16,
                "mshr_size": 16, "latency": 10, "prefetcher": "no", "replacement": "lru"},
        "LLC": {"sets": _llc_sets(cores, llc_per_core_mb), "ways": 16, "rq_size": 32, "wq_size": 32, "pq_size": 16,
                "mshr_size": llc_mshr if llc_mshr else 16, "latency": 20, "prefetcher": "no", "replacement": policy},
        "physical_memory": {"size": _physical_memory_bytes(cores), "latency": 50},
        "virtual_memory": {"vmem_shared_cpus": list(range(cores)) if regime == "shared" else []},
        "private_coherence": private_coherence,
        **({"coherence_latency": coherence_latency} if coherence_latency else {}),
        **({"sync_mutex_order": sync_mutex_order} if sync_mutex_order else {}),
        **({"rmw_as_rfo": bool(rmw_as_rfo)} if rmw_as_rfo is not None else {}),
        **({"sync_lock_word": sync_lock_word} if sync_lock_word else {}),
        **({"sync_lead_limit": sync_lead_limit} if sync_lead_limit else {}),
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--policy", required=True, choices=POLICIES)
    ap.add_argument("--cores", type=int, required=True)
    ap.add_argument("--regime", choices=["shared", "private"], required=True,
                    help="shared = the threads of one program share one address space; private = stock ChampSim (each core its own memory)")
    ap.add_argument("--llc-per-core-mb", type=float, default=None,
                    help="scale the LLC with the core count instead of a fixed 2 MB "
                         "(e.g. 2 gives 8 MB at 4 cores, 32 MB at 16). Omit for 2 MB.")
    ap.add_argument("--private-coherence", type=int, choices=[0, 1, 2], default=0,
                    help="0 = none (default); 1 = an ownership request reaching the LLC "
                         "invalidates other cores' private copies; 2 = 1, plus a store that "
                         "hits a shared private copy takes the line too (the upgrade)")
    ap.add_argument("--coherence-latency", type=int, default=0,
                    help="cycles a request that must take a line from other cores waits "
                         "for the invalidations (needs --private-coherence 2; 0 = none, the default)")
    ap.add_argument("--sync-mutex-order", choices=["timing", "recorded"], default=None,
                    help="synchronised replay: a mutex goes to whichever core the simulated timing "
                         "brings first (timing, the simulator's default when omitted) or in the "
                         "traced run's order (recorded). Only traces whose mutex records carry "
                         "addresses are affected")
    ap.add_argument("--llc-mshr", type=int, default=None,
                    help="the LLC's MSHRs (default 16)")
    ap.add_argument("--rmw-as-rfo", type=int, choices=[0, 1], default=None,
                    help="0 issues a read-modify-write's load as a load, as upstream ChampSim "
                         "does; 1 (the simulator's default when omitted) as an RFO")
    ap.add_argument("--sync-lock-word", choices=["none", "request"], default=None,
                    help="a mutex acquire held while another core holds the mutex (or is ahead "
                         "in its queue) issues one ownership request for the lock word (request); "
                         "none, the simulator's default when omitted, issues nothing")
    ap.add_argument("--sync-lead-limit", type=int, default=None,
                    help="a diagnostic only: hold a core at dispatch while it has retired more "
                         "than N instructions beyond the slowest core not waiting at a sync record and "
                         "not done (0 or omitted: off)")
    ap.add_argument("-o", "--output", help="write here instead of stdout")
    args = ap.parse_args()

    text = json.dumps(build(args.policy, args.cores, args.regime, args.llc_per_core_mb,
                            args.private_coherence, args.coherence_latency, args.sync_mutex_order, args.llc_mshr, args.rmw_as_rfo,
                            args.sync_lock_word, args.sync_lead_limit), indent=2) + "\n"
    if args.output:
        with open(args.output, "w") as fh:
            fh.write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
