// Hawkeye (Jain and Lin, ISCA 2016), ported from the authors' CRC2 artifact.
#include "hawkeye.h"

#include <algorithm>
#include <cassert>

#include "champsim.h"

namespace
{
int ilog2(long x)
{
  int r = 0;
  while (x > 1) {
    x >>= 1;
    ++r;
  }
  return r;
}

uint64_t CRC(uint64_t address)
{
  unsigned long long crcPolynomial = 3988292384ULL;
  unsigned long long result = address;
  for (unsigned int i = 0; i < 32; i++) {
    if ((result & 1) == 1)
      result = (result >> 1) ^ crcPolynomial;
    else
      result >>= 1;
  }
  return result;
}

uint64_t bitmask(int l) { return (l == 64) ? ~0ULL : ((1ULL << l) - 1ULL); }
uint64_t bits(uint64_t x, int i, int l) { return (x >> i) & bitmask(l); }

constexpr int LOG2_BLOCK = 6;
}


bool hawkeye::Predictor::get_prediction(uint64_t pc) const
{
  return counters.at(CRC(pc) % PCMAP_SIZE) >= ((MAX_PCMAP + 1) / 2);
}

void hawkeye::Predictor::increase(uint64_t pc)
{
  int& c = counters.at(CRC(pc) % PCMAP_SIZE);
  if (c < MAX_PCMAP)
    c++;
  else
    c = MAX_PCMAP;
}

void hawkeye::Predictor::decrease(uint64_t pc)
{
  int& c = counters.at(CRC(pc) % PCMAP_SIZE);
  if (c != 0)
    c--;
}


bool hawkeye::OPTgen::is_cache(uint64_t val, uint64_t endVal)
{
  bool cache = true;
  uint64_t count = endVal;
  while (count != val) {
    if (liveness_intervals.at(count) >= cache_size) {
      cache = false;
      break;
    }
    count = (count + 1) % liveness_intervals.size();
  }

  if (cache) {
    count = endVal;
    while (count != val) {
      liveness_intervals.at(count)++;
      count = (count + 1) % liveness_intervals.size();
    }
    num_cache++;
  }
  return cache;
}


champsim::modules::replacement::register_module<hawkeye> hawkeye_register("hawkeye");

hawkeye::hawkeye(champsim::modules::ModuleBuilder builder)
    : NUM_SET(static_cast<long>(builder.get_parent<champsim::modules::cache_module>()->num_sets())),
      NUM_WAY(static_cast<long>(builder.get_parent<champsim::modules::cache_module>()->num_ways()))
{
  LOG2_LLC_SET = ilog2(NUM_SET);

  rrip.assign(static_cast<std::size_t>(NUM_SET * NUM_WAY), MAXRRIP);
  sample_signature.assign(static_cast<std::size_t>(NUM_SET * NUM_WAY), 0);
  prefetching_line.assign(static_cast<std::size_t>(NUM_SET * NUM_WAY), 0);
  set_timer.assign(static_cast<std::size_t>(NUM_SET), 0);

  optgen_occup_vector.resize(static_cast<std::size_t>(NUM_SET));
  for (auto& og : optgen_occup_vector)
    og.init(static_cast<uint64_t>(NUM_WAY) - 2);

  cache_history_sampler.clear();
  cache_history_sampler.resize(SAMPLER_SETS);

  predictor_demand.init();
  predictor_prefetch.init();
}

bool hawkeye::is_sampled_set(long set) const
{
  const uint64_t s = static_cast<uint64_t>(set);
  const int shift = std::max(0, LOG2_LLC_SET - 6);
  return bits(s, 0, 6) == bits(s, shift, 6);
}

void hawkeye::update_cache_history(std::size_t sample_set, uint32_t currentVal)
{
  for (auto& e : cache_history_sampler.at(sample_set)) {
    if (e.second.lru < currentVal)
      e.second.lru++;
  }
}


long hawkeye::find_victim(uint32_t , uint64_t , long set, const champsim::cache_block* , champsim::address ,
                          champsim::address , access_type )
{
  const std::size_t base = static_cast<std::size_t>(set * NUM_WAY);

  for (long way = 0; way < NUM_WAY; way++) {
    if (rrip.at(base + static_cast<std::size_t>(way)) == MAXRRIP)
      return way;
  }

  unsigned max_rrpv = 0;
  long victim = 0;
  for (long way = 0; way < NUM_WAY; way++) {
    if (rrip.at(base + static_cast<std::size_t>(way)) >= max_rrpv) {
      max_rrpv = rrip.at(base + static_cast<std::size_t>(way));
      victim = way;
    }
  }

  if (is_sampled_set(set)) {
    const std::size_t idx = base + static_cast<std::size_t>(victim);
    if (prefetching_line.at(idx))
      predictor_prefetch.decrease(sample_signature.at(idx));
    else
      predictor_demand.decrease(sample_signature.at(idx));
    stat_detrains++;
  }

  return victim;
}


void hawkeye::replacement_cache_fill(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip,
                                     champsim::address , access_type type)
{
  stat_fills++;
  handle_access(triggering_cpu, set, way, full_addr, ip, type, false);
}

void hawkeye::update_replacement_state(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip,
                                       champsim::address , access_type type, bool hit)
{
  if (!hit)
    return;
  stat_hits++;
  handle_access(triggering_cpu, set, way, full_addr, ip, type, true);
}


void hawkeye::handle_access(uint32_t , long set, long way, champsim::address full_addr, champsim::address ip, access_type type, bool hit)
{
  if (type == access_type::WRITE)
    return;

  const uint64_t paddr = (full_addr.to<uint64_t>() >> LOG2_BLOCK) << LOG2_BLOCK;
  const uint64_t PC = ip.to<uint64_t>();
  const std::size_t base = static_cast<std::size_t>(set * NUM_WAY);
  const std::size_t line = base + static_cast<std::size_t>(way);

  if (type == access_type::PREFETCH) {
    if (!hit)
      prefetching_line.at(line) = 1;
  } else {
    prefetching_line.at(line) = 0;
  }

  if (is_sampled_set(set)) {
    const uint64_t currentVal = set_timer.at(static_cast<std::size_t>(set)) % OPTGEN_SIZE;
    const uint64_t sample_tag = CRC(paddr >> 12) % 256;
    const std::size_t sample_set = static_cast<std::size_t>((paddr >> LOG2_BLOCK) % SAMPLER_SETS);

    auto& hist_set = cache_history_sampler.at(sample_set);
    auto found = hist_set.find(sample_tag);
    auto& og = optgen_occup_vector.at(static_cast<std::size_t>(set));

    if ((type != access_type::PREFETCH) && found != hist_set.end()) {
      HISTORY& h = found->second;

      uint64_t current_time = set_timer.at(static_cast<std::size_t>(set));
      if (current_time < h.previousVal)
        current_time += TIMER_SIZE;
      const uint64_t previousVal = h.previousVal % OPTGEN_SIZE;
      const bool isWrap = (current_time - h.previousVal) > OPTGEN_SIZE;

      if (!isWrap && og.is_cache(currentVal, previousVal)) {
        if (h.prefetching)
          predictor_prefetch.increase(h.PCval);
        else
          predictor_demand.increase(h.PCval);
      } else {
        if (h.prefetching)
          predictor_prefetch.decrease(h.PCval);
        else
          predictor_demand.decrease(h.PCval);
      }

      og.set_access(currentVal);
      update_cache_history(sample_set, h.lru);
      h.prefetching = false;
    } else if (found == hist_set.end()) {
      if (hist_set.size() == SAMPLER_HIST) {
        uint64_t addr_val = 0;
        for (auto& e : hist_set) {
          if (e.second.lru == (SAMPLER_HIST - 1)) {
            addr_val = e.first;
            break;
          }
        }
        hist_set.erase(addr_val);
      }

      hist_set[sample_tag] = HISTORY{};
      if (type == access_type::PREFETCH) {
        hist_set[sample_tag].set_prefetch();
        og.set_prefetch(currentVal);
      } else {
        og.set_access(currentVal);
      }

      update_cache_history(sample_set, static_cast<uint32_t>(SAMPLER_HIST - 1));
    } else {
      HISTORY& h = found->second;
      const uint64_t previousVal = h.previousVal % OPTGEN_SIZE;

      if (set_timer.at(static_cast<std::size_t>(set)) - h.previousVal < 5 * NUM_CPUS) {
        if (og.is_cache(currentVal, previousVal)) {
          if (h.prefetching)
            predictor_prefetch.increase(h.PCval);
          else
            predictor_demand.increase(h.PCval);
        }
      }

      h.set_prefetch();
      og.set_prefetch(currentVal);
      update_cache_history(sample_set, h.lru);
    }

    hist_set[sample_tag].update(static_cast<uint32_t>(set_timer.at(static_cast<std::size_t>(set))), PC);
    hist_set[sample_tag].lru = 0;
    set_timer.at(static_cast<std::size_t>(set)) = (set_timer.at(static_cast<std::size_t>(set)) + 1) % TIMER_SIZE;
  }

  bool prediction = predictor_demand.get_prediction(PC);
  if (type == access_type::PREFETCH)
    prediction = predictor_prefetch.get_prediction(PC);

  sample_signature.at(line) = PC;

  if (!prediction) {
    rrip.at(line) = MAXRRIP;
  } else {
    rrip.at(line) = 0;
    if (!hit) {
      bool isMaxVal = false;
      for (long i = 0; i < NUM_WAY; i++) {
        if (rrip.at(base + static_cast<std::size_t>(i)) == MAXRRIP - 1)
          isMaxVal = true;
      }
      for (long i = 0; i < NUM_WAY; i++) {
        if (!isMaxVal && rrip.at(base + static_cast<std::size_t>(i)) < MAXRRIP - 1)
          rrip.at(base + static_cast<std::size_t>(i))++;
      }
    }
    rrip.at(line) = 0;
  }
}

void hawkeye::replacement_final_stats()
{
  uint64_t hits = 0;
  uint64_t accesses = 0;
  for (const auto& og : optgen_occup_vector) {
    hits += og.num_cache;
    accesses += og.access;
  }

  fmt::print("\nHawkeye: fills {} hits {} detrains {}\n", stat_fills, stat_hits, stat_detrains);
  fmt::print("Hawkeye: OPTgen hits {} accesses {} hit rate {:.2f}%\n", hits, accesses, accesses ? 100.0 * static_cast<double>(hits) / static_cast<double>(accesses) : 0.0);
}
