// Hawkeye (Jain and Lin, ISCA 2016), ported from the authors' CRC2 artifact.
#ifndef REPLACEMENT_HAWKEYE_H
#define REPLACEMENT_HAWKEYE_H

#include <cstdint>
#include <map>
#include <vector>

#include "cache.h"
#include "modules.h"

struct hawkeye : public champsim::modules::replacement {
  static constexpr unsigned MAXRRIP = 7;
  static constexpr std::size_t OPTGEN_SIZE = 128;
  static constexpr int MAX_PCMAP = 31;
  static constexpr std::size_t PCMAP_SIZE = 2048;
  static constexpr std::size_t SAMPLER_ENTRIES = 2800;
  static constexpr std::size_t SAMPLER_HIST = 8;
  static constexpr std::size_t SAMPLER_SETS = SAMPLER_ENTRIES / SAMPLER_HIST;
  static constexpr uint64_t TIMER_SIZE = 1024;

  long NUM_SET = 0;
  long NUM_WAY = 0;
  int LOG2_LLC_SET = 0;

  struct Predictor {
    std::vector<int> counters;
    void init() { counters.assign(PCMAP_SIZE, (MAX_PCMAP + 1) / 2); }
    bool get_prediction(uint64_t pc) const;
    void increase(uint64_t pc);
    void decrease(uint64_t pc);
  };
  Predictor predictor_demand;
  Predictor predictor_prefetch;

  struct OPTgen {
    std::vector<unsigned> liveness_intervals;
    uint64_t num_cache = 0;
    uint64_t access = 0;
    uint64_t cache_size = 0;

    void init(uint64_t size)
    {
      num_cache = 0;
      access = 0;
      cache_size = size;
      liveness_intervals.assign(OPTGEN_SIZE, 0u);
    }
    void set_access(uint64_t val)
    {
      access++;
      liveness_intervals[val] = 0;
    }
    void set_prefetch(uint64_t val) { liveness_intervals[val] = 0; }
    bool is_cache(uint64_t val, uint64_t endVal);
  };
  std::vector<OPTgen> optgen_occup_vector;

  struct HISTORY {
    uint64_t PCval = 0;
    uint32_t previousVal = 0;
    uint32_t lru = 0;
    bool prefetching = false;

    void update(uint32_t currentVal, uint64_t PC)
    {
      previousVal = currentVal;
      PCval = PC;
    }
    void set_prefetch() { prefetching = true; }
  };
  std::vector<std::map<uint64_t, HISTORY>> cache_history_sampler;

  std::vector<unsigned> rrip;
  std::vector<uint64_t> sample_signature;
  std::vector<uint8_t> prefetching_line;
  std::vector<uint64_t> set_timer;

  uint64_t stat_fills = 0;
  uint64_t stat_hits = 0;
  uint64_t stat_detrains = 0;

  explicit hawkeye(champsim::modules::ModuleBuilder builder);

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
  void update_cache_history(std::size_t sample_set, uint32_t currentVal);
};

#endif
