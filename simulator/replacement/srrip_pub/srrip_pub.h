// SRRIP with the published insertion (RRPV 2 on a fill; upstream's srrip inserts at 3).
#ifndef REPLACEMENT_SRRIP_PUB_H
#define REPLACEMENT_SRRIP_PUB_H

#include <cstdint>
#include <vector>

#include "cache.h"
#include "modules.h"

struct srrip_pub_set_helper {
  using rrpv_type = int;
  static constexpr rrpv_type maxRRPV = 3;

  std::vector<rrpv_type> rrpv_values;
  rrpv_type& get_rrpv(long way);

  explicit srrip_pub_set_helper(long ways);

  long victim();
  void update(long way, bool hit);
};

struct srrip_pub : public champsim::modules::replacement {

  std::vector<srrip_pub_set_helper> sets;
  uint64_t fills = 0;
  uint64_t fills_at_2 = 0;

  explicit srrip_pub(champsim::modules::ModuleBuilder builder);
  srrip_pub(champsim::modules::cache_module* cache, long sets_, long ways_);

  void initialize_replacement() override {}
  long find_victim(uint32_t triggering_cpu, uint64_t instr_id, long set, const champsim::cache_block* current_set, champsim::address ip,
                   champsim::address full_addr, access_type type) override;
  void update_replacement_state(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr,
                                access_type type, bool hit) override;
  void replacement_cache_fill(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr,
                              access_type type) override;
  void replacement_final_stats() override;
};

#endif
