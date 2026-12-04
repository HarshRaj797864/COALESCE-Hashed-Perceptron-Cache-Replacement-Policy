// SRRIP with a coherence retention bias: victim selection favours keeping MODIFIED lines and lines with two or more sharers.
#ifndef SRRIP_BIAS_H
#define SRRIP_BIAS_H

#include <vector>

#include "cache.h"
#include "modules.h"

struct srrip_bias : champsim::modules::replacement {
  using rrpv_type = int;
  static constexpr rrpv_type maxRRPV = 3;

  static constexpr rrpv_type BIAS_MODIFIED = 1;
  static constexpr rrpv_type BIAS_SHARED = 1;
  static constexpr int SHARED_THRESHOLD = 2;

  long NUM_SET = 0;
  long NUM_WAY = 0;
  std::vector<rrpv_type> rrpv_values;

  explicit srrip_bias(champsim::modules::ModuleBuilder builder);
  srrip_bias(long sets, long ways);

  void initialize_replacement() override {}

  rrpv_type& get_rrpv(long set, long way);

  long find_victim(uint32_t triggering_cpu, uint64_t instr_id, long set, const champsim::cache_block* current_set, champsim::address ip,
                   champsim::address full_addr, access_type type) override;

  void replacement_cache_fill(uint32_t , long , long , champsim::address , champsim::address ,
                              champsim::address , access_type ) override
  {
  }

  void update_replacement_state(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr,
                                access_type type, bool hit) override;

  void replacement_final_stats() override {}
};

#endif
