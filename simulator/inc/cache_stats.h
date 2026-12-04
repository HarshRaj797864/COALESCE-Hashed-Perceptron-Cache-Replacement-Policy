#ifndef CACHE_STATS_H
#define CACHE_STATS_H

#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

#include "access_type.h"
#include "champsim.h"
#include "event_counter.h"

struct cache_stats {
  std::string name;
  // prefetch stats
  uint64_t pf_requested = 0;
  uint64_t pf_issued = 0;
  uint64_t pf_useful = 0;
  uint64_t pf_useless = 0;
  uint64_t pf_fill = 0;

  champsim::stats::event_counter<std::pair<access_type, std::remove_cv_t<decltype(NUM_CPUS)>>> hits = {};
  champsim::stats::event_counter<std::pair<access_type, std::remove_cv_t<decltype(NUM_CPUS)>>> misses = {};
  champsim::stats::event_counter<std::pair<access_type, std::remove_cv_t<decltype(NUM_CPUS)>>> miss_merge = {};
  champsim::stats::event_counter<std::pair<access_type, std::remove_cv_t<decltype(NUM_CPUS)>>> fill = {};

  uint64_t coherence_invalidations = 0;

  uint64_t coherence_write_hit_other_sharer_events = 0;

  uint64_t coherence_rfo_hit_other_sharer_events = 0;
  uint64_t coherence_rfo_hit_other_sharers = 0;

  uint64_t coherence_dir_rfo_presence_events = 0;
  uint64_t coherence_dir_rfo_presence_others = 0;
  uint64_t coherence_dir_rfo_protocol_events = 0;
  uint64_t coherence_dir_rfo_protocol_others = 0;
  uint64_t coherence_dir_selfcheck_mismatches = 0;
  uint64_t coherence_dir_registered = 0;

  uint64_t coherence_dir_copies_invalidated = 0;
  uint64_t coherence_dir_upgrade_events = 0;
  uint64_t coherence_dir_upgrade_cores = 0;
  uint64_t coherence_dir_upgrade_presence_events = 0;
  uint64_t coherence_dir_stale_fills = 0;
  uint64_t coherence_dir_stale_holders = 0;
  uint64_t coherence_latency_waits = 0;
  uint64_t coherence_dir_rfo_bounded_events = 0;
  uint64_t coherence_dir_upgrade_bounded_events = 0;
  uint64_t coherence_dir_rfo_g5_events = 0;
  uint64_t coherence_dir_rfo_g5_cores = 0;
  uint64_t coherence_dir_upgrade_g5_events = 0;
  uint64_t coherence_dir_upgrade_g5_cores = 0;
  uint64_t coherence_dir_view_order_violations = 0;
  uint64_t coherence_dir_upgrade_g5_silent = 0;
  uint64_t coherence_dir_view_order_by_silent = 0;
  uint64_t coherence_dir_view_order_unexplained = 0;
  uint64_t coherence_dir_load_g5_owner_events = 0;
  uint64_t coherence_dir_otherread_g5_owner_events = 0;
  uint64_t coherence_dir_rfo_g5i_events = 0;
  uint64_t coherence_dir_rfo_g5i_cores = 0;
  uint64_t coherence_dir_gone_store_g5i_events = 0;
  uint64_t coherence_dir_gone_store_g5i_cores = 0;
  uint64_t coherence_dir_upgrade_g5i_events = 0;
  uint64_t coherence_dir_upgrade_g5i_cores = 0;
  uint64_t coherence_dir_g5i_relistings = 0;
  uint64_t coherence_dir_g5i_gone_marks = 0;
  uint64_t coherence_dir_g5i_gone_without_copy = 0;
  uint64_t coherence_dir_g5i_outside_g5 = 0;

  uint64_t coherence_sharer_hist[17] = {0};

  long total_miss_latency_cycles{};
};

cache_stats operator-(cache_stats lhs, cache_stats rhs);

namespace champsim
{
struct cache_queue_stats {
  uint64_t RQ_ACCESS = 0;
  uint64_t RQ_FULL = 0;
  uint64_t RQ_TO_CACHE = 0;
  uint64_t PQ_ACCESS = 0;
  uint64_t PQ_FULL = 0;
  uint64_t PQ_TO_CACHE = 0;
  uint64_t WQ_ACCESS = 0;
  uint64_t WQ_FULL = 0;
  uint64_t WQ_TO_CACHE = 0;
};
} // namespace champsim

#endif
