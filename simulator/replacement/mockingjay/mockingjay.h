// Mockingjay (Shah, Jain and Lin, HPCA 2022), ported from the authors' artifact (github.com/ishanashah/Mockingjay).
#ifndef REPLACEMENT_MOCKINGJAY_H
#define REPLACEMENT_MOCKINGJAY_H

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "cache.h"
#include "modules.h"

struct mockingjay : public champsim::modules::replacement {
  static constexpr int HISTORY = 8;
  static constexpr int GRANULARITY = 8;
  static constexpr int SAMPLED_CACHE_WAYS = 5;
  static constexpr int LOG2_SAMPLED_CACHE_SETS = 4;
  static constexpr int TIMESTAMP_BITS = 8;
  static constexpr double TEMP_DIFFERENCE = 1.0 / 16.0;

  long NUM_SET = 0;
  long NUM_WAY = 0;
  int LOG2_LLC_SET = 0;
  int LOG2_LLC_SIZE = 0;
  int LOG2_SAMPLED_SETS = 0;
  int SAMPLED_CACHE_TAG_BITS = 0;
  int PC_SIGNATURE_BITS = 0;
  int LOG2_BLOCK = 0;

  int INF_RD = 0;
  int INF_ETR = 0;
  int MAX_RD = 0;
  double FLEXMIN_PENALTY = 0.0;

  std::vector<int> etr;
  std::vector<int> etr_clock;
  std::vector<int> current_timestamp;

  std::unordered_map<uint64_t, int> rdp;

  struct SampledCacheLine {
    bool valid = false;
    uint64_t tag = 0;
    uint64_t signature = 0;
    int timestamp = 0;
  };
  std::unordered_map<uint32_t, std::vector<SampledCacheLine>> sampled_cache;

  uint64_t stat_victims = 0;
  uint64_t stat_bypasses = 0;
  uint64_t stat_fills = 0;
  uint64_t stat_hits = 0;
  uint64_t stat_victim_etr_pos = 0;
  uint64_t stat_victim_etr_neg = 0;
  uint64_t stat_victim_etr_zero = 0;

  explicit mockingjay(champsim::modules::ModuleBuilder builder);

  void initialize_replacement() override {}

  long find_victim(uint32_t triggering_cpu, uint64_t instr_id, long set, const champsim::cache_block* current_set, champsim::address ip,
                   champsim::address full_addr, access_type type) override;

  void replacement_cache_fill(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr,
                              access_type type) override;

  void update_replacement_state(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr,
                                access_type type, bool hit) override;

  void replacement_final_stats() override;

private:
  void handle_access(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, access_type type, bool hit);

  bool is_sampled_set(long set) const;
  uint64_t get_pc_signature(uint64_t pc, bool hit, bool prefetch, uint32_t core) const;
  uint32_t get_sampled_cache_index(uint64_t full_addr) const;
  uint64_t get_sampled_cache_tag(uint64_t x) const;
  int search_sampled_cache(uint64_t block_address, uint32_t set);
  void detrain(uint32_t set, int way);
  int temporal_difference(int init, int sample) const;
  int increment_timestamp(int input) const;
  int time_elapsed(int global, int local) const;
};

#endif
