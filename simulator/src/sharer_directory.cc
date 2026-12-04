// Sharer directory for the private caches: which cores hold each line, so a store can invalidate the other copies.
#include "sharer_directory.h"

#include <array>
#include <cassert>
#include <cstdlib>
#include <regex>
#include <stdexcept>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include <fmt/core.h>

namespace
{
struct dir_entry {
  uint64_t presence = 0;
  uint32_t protocol = 0;
  uint32_t stale = 0;
  uint32_t bounded = 0;
  bool llc = false;
  uint32_t g5 = 0;
  bool g5_excl = false;
  uint32_t g5_silent = 0;
  uint32_t g5i = 0;
  bool g5i_excl = false;
  uint32_t gone = 0;
};

std::unordered_map<uint64_t, dir_entry>& table()
{
  static std::unordered_map<uint64_t, dir_entry> t;
  return t;
}

unsigned& registered()
{
  static unsigned n = 0;
  return n;
}

unsigned& coherence_level()
{
  static unsigned l = 0;
  return l;
}

unsigned& latency_cycles()
{
  static unsigned c = 0;
  return c;
}

bool& rmw_rfo_flag()
{
  static bool on = true;
  return on;
}

auto& invalidators()
{
  static std::array<std::function<void(uint64_t)>, champsim::coherence::dir_max_cpus * champsim::coherence::dir_levels> a;
  return a;
}

uint64_t presence_bit(unsigned cpu, unsigned level)
{
  assert(cpu < champsim::coherence::dir_max_cpus && level < champsim::coherence::dir_levels);
  return uint64_t{1} << (cpu * champsim::coherence::dir_levels + level);
}

uint32_t cores_of(uint64_t presence)
{
  uint32_t cores = 0;
  for (unsigned c = 0; presence != 0; ++c, presence >>= champsim::coherence::dir_levels) {
    if (presence & ((uint64_t{1} << champsim::coherence::dir_levels) - 1))
      cores |= uint32_t{1} << c;
  }
  return cores;
}

void erase_if_empty(std::unordered_map<uint64_t, dir_entry>::iterator it)
{
  if (it->second.presence == 0 && it->second.protocol == 0 && it->second.stale == 0 && it->second.bounded == 0 && !it->second.llc && it->second.g5 == 0
      && it->second.g5i == 0 && it->second.gone == 0)
    table().erase(it);
}

void g5_forget_all(dir_entry& e)
{
  e.g5 = 0;
  e.g5_excl = false;
  e.g5_silent = 0;
}

void g5_silent_trim(dir_entry& e) { e.g5_silent &= e.g5 & ~e.bounded; }

void g5_own(dir_entry& e, unsigned cpu)
{
  e.g5 = uint32_t{1} << cpu;
  e.g5_excl = true;
  e.g5_silent = 0;
}

void g5i_forget_all(dir_entry& e)
{
  e.g5i = 0;
  e.g5i_excl = false;
}
void g5i_own(dir_entry& e, unsigned cpu)
{
  e.g5i = uint32_t{1} << cpu;
  e.g5i_excl = true;
}
void g5i_read(dir_entry& e, unsigned cpu)
{
  const uint32_t me = uint32_t{1} << cpu;
  if ((e.g5i & ~me) == 0) {
    g5i_own(e, cpu);
  } else {
    e.g5i |= me;
    e.g5i_excl = false;
  }
}

void invalidate_others(uint64_t line, unsigned cpu)
{
  using namespace champsim::coherence;
  const uint64_t held = table().at(line).presence;
  for (unsigned c = 0; c < dir_max_cpus; ++c) {
    if (c == cpu)
      continue;
    for (unsigned level = 0; level < dir_levels; ++level) {
      if ((held & presence_bit(c, level)) != 0)
        invalidators().at(c * dir_levels + level)(line);
    }
  }
  auto& e = table().at(line);
  assert((cores_of(e.presence) & ~(uint32_t{1} << cpu)) == 0);
  e.stale = ~(uint32_t{1} << cpu);
}
}

namespace champsim::coherence
{
std::pair<int, int> private_cache_of(const std::string& name)
{
  static const std::regex pat{"^cpu([0-9]+)_(L1I|L1D|L2C)$"};
  std::smatch m;
  if (!std::regex_match(name, m, pat))
    return {-1, -1};
  const int level = m[2] == "L1I" ? 0 : (m[2] == "L1D" ? 1 : 2);
  return {std::stoi(m[1]), level};
}

void dir_register_private_cache(unsigned cpu, unsigned level, std::function<void(uint64_t)> invalidate)
{
  assert(cpu < dir_max_cpus && level < dir_levels);
  invalidators().at(cpu * dir_levels + level) = std::move(invalidate);
  ++registered();
}
unsigned dir_registered_private_caches() { return registered(); }

void set_private_coherence(unsigned level)
{
  if (level > 2)
    throw std::invalid_argument("private_coherence must be 0, 1 or 2");
  coherence_level() = level;
}
unsigned private_coherence() { return coherence_level(); }

void set_coherence_latency(unsigned cycles)
{
  if (cycles > 0 && coherence_level() < 2)
    throw std::invalid_argument("coherence_latency needs private_coherence 2");
  latency_cycles() = cycles;
}
unsigned coherence_latency() { return latency_cycles(); }

void set_rmw_as_rfo(bool on) { rmw_rfo_flag() = on; }
bool rmw_as_rfo() { return rmw_rfo_flag(); }

dir_lookup dir_peek(uint64_t line, unsigned cpu)
{
  assert(cpu < dir_max_cpus);
  const uint32_t me = uint32_t{1} << cpu;
  dir_lookup r;
  auto it = table().find(line);
  if (it == table().end())
    return r;
  r.presence_others = cores_of(it->second.presence) & ~me;
  r.protocol_others = it->second.protocol & ~me;
  return r;
}

bool inclusive_view()
{
  static const bool on = [] {
    const char* v = std::getenv("COHERENCE_INCLUSIVE_VIEW");
    return v != nullptr && *v != '\0' && std::string{v} != "0";
  }();
  return on;
}

void dir_fill(uint64_t line, unsigned cpu, unsigned level)
{
  auto& e = table()[line];
  e.presence |= presence_bit(cpu, level);
  if (inclusive_view() && level == 2 && !e.llc)
    e.gone |= uint32_t{1} << cpu;
}

void dir_evict(uint64_t line, unsigned cpu, unsigned level)
{
  auto it = table().find(line);
  if (it == table().end())
    return;
  auto& e = it->second;
  e.presence &= ~presence_bit(cpu, level);
  if ((cores_of(e.presence) & (uint32_t{1} << cpu)) == 0 && e.g5_excl && e.g5 == (uint32_t{1} << cpu))
    g5_forget_all(e);
  if (e.presence == 0 && !e.llc) {
    e.bounded = 0;
    g5_forget_all(e);
  }
  g5_silent_trim(e);
  if (inclusive_view()) {
    const uint32_t me = uint32_t{1} << cpu;
    if ((cores_of(e.presence) & me) == 0) {
      e.gone &= ~me;
      if (e.g5i_excl && e.g5i == me)
        g5i_forget_all(e);
    }
    if ((cores_of(e.presence) & ~e.gone) == 0 && !e.llc)
      g5i_forget_all(e);
  }
  erase_if_empty(it);
}

void dir_llc_fill(uint64_t line) { table()[line].llc = true; }

unsigned dir_llc_evict(uint64_t line)
{
  auto it = table().find(line);
  if (it == table().end())
    return 0;
  it->second.llc = false;
  if (it->second.presence == 0) {
    it->second.bounded = 0;
    g5_forget_all(it->second);
  }
  g5_silent_trim(it->second);
  unsigned marked = 0;
  if (inclusive_view()) {
    auto& e = it->second;
    const uint32_t holders = cores_of(e.presence);
    marked = static_cast<unsigned>(__builtin_popcount(holders & ~e.gone));
    e.gone |= holders;
    g5i_forget_all(e);
  }
  erase_if_empty(it);
  return marked;
}

dir_lookup dir_llc_request(uint64_t line, unsigned cpu, dir_req kind)
{
  assert(cpu < dir_max_cpus);
  const uint32_t me = uint32_t{1} << cpu;
  auto& e = table()[line];
  dir_lookup r;
  r.presence_others = cores_of(e.presence) & ~me;
  r.protocol_others = e.protocol & ~me;
  r.bounded_others = e.bounded & ~me;
  r.g5_others = e.g5 & ~me;
  r.g5_excl_others = e.g5_excl && (e.g5 & ~me) != 0;
  const bool incl = inclusive_view();
  if (incl)
    r.g5i_others = e.g5i & ~me;
  switch (kind) {
  case dir_req::read:
    e.protocol |= me;
    break;
  case dir_req::store:
    e.protocol = me;
    break;
  case dir_req::writeback:
    e.protocol &= ~me;
    break;
  }
  if (coherence_level() >= 1) {
    if (kind == dir_req::store)
      invalidate_others(line, cpu);
    else if (kind == dir_req::read)
      table().at(line).stale &= ~me;
  }
  {
    auto& b = table().at(line).bounded;
    if (kind == dir_req::read)
      b |= me;
    else if (kind == dir_req::store)
      b = me;
    else
      b &= ~me;
  }
  {
    auto& g = table().at(line);
    if (kind == dir_req::read) {
      if ((g.g5 & ~me) == 0) {
        g5_own(g, cpu);
      } else {
        g.g5 |= me;
        g.g5_excl = false;
      }
    } else if (kind == dir_req::store) {
      g5_own(g, cpu);
    } else {
      g.g5 &= ~me;
      if (g.g5 == 0)
        g.g5_excl = false;
    }
    g5_silent_trim(g);
  }
  if (incl) {
    auto& g = table().at(line);
    if (kind == dir_req::read) {
      g.gone &= ~me;
      g5i_read(g, cpu);
    } else if (kind == dir_req::store) {
      g.gone &= ~me;
      g5i_own(g, cpu);
    } else {
      g.g5i &= ~me;
      if (g.g5i == 0)
        g.g5i_excl = false;
    }
  }
  erase_if_empty(table().find(line));
  return r;
}

dir_lookup dir_private_ownership_hit(uint64_t line, unsigned cpu)
{
  assert(cpu < dir_max_cpus);
  const uint32_t me = uint32_t{1} << cpu;
  dir_lookup r;
  auto it = table().find(line);
  if (it == table().end())
    return r;
  r.presence_others = cores_of(it->second.presence) & ~me;
  r.protocol_others = it->second.protocol & ~me;
  r.bounded_others = it->second.bounded & ~me;
  r.g5_others = it->second.g5 & ~me;
  const bool incl = inclusive_view();
  if (incl) {
    r.g5i_others = it->second.g5i & ~me;
    r.g5i_gone = (it->second.gone & me) != 0;
  }
  if (r.presence_others == 0 && r.protocol_others == 0) {
    auto& e = it->second;
    const uint32_t kept = e.g5_silent & e.g5;
    const uint32_t relisted = ((e.bounded | e.g5) & me) == 0 ? me : 0;
    g5_own(e, cpu);
    e.g5_silent = kept | relisted;
    g5_silent_trim(e);
    r.g5_relisted = relisted != 0;
    if (incl) {
      e.gone &= ~me;
      g5i_own(e, cpu);
    }
    return r;
  }
  it->second.protocol = me;
  invalidate_others(line, cpu);
  table().at(line).bounded = me;
  g5_own(table().at(line), cpu);
  if (incl) {
    auto& e = table().at(line);
    e.gone &= ~me;
    g5i_own(e, cpu);
  }
  return r;
}

bool dir_private_read_hit(uint64_t line, unsigned cpu)
{
  if (!inclusive_view())
    return false;
  assert(cpu < dir_max_cpus);
  const uint32_t me = uint32_t{1} << cpu;
  auto it = table().find(line);
  if (it == table().end() || (it->second.gone & me) == 0)
    return false;
  it->second.gone &= ~me;
  g5i_read(it->second, cpu);
  return true;
}

std::FILE* dir_event_log()
{
  static std::FILE* const f = [] {
    const char* path = std::getenv("COHERENCE_EVENT_LOG");
    return (path != nullptr && *path != '\0') ? std::fopen(path, "w") : nullptr;
  }();
  return f;
}

namespace
{
struct position_state {
  std::vector<uint64_t> pos, from, to;
  std::vector<std::map<uint64_t, uint64_t>> bins;
  void grow(unsigned cpu)
  {
    if (cpu >= std::size(pos)) {
      pos.resize(cpu + 1, 0);
      from.resize(cpu + 1, 0);
      to.resize(cpu + 1, 0);
      bins.resize(cpu + 1);
    }
  }
};
position_state& positions()
{
  static position_state p;
  return p;
}
}

uint64_t position_bins()
{
  static const uint64_t b = [] {
    const char* v = std::getenv("COHERENCE_POSITION_BINS");
    return (v != nullptr && *v != '\0') ? std::stoull(v) : uint64_t{0};
  }();
  return b;
}

void note_position(unsigned cpu, uint64_t retired)
{
  auto& p = positions();
  p.grow(cpu);
  p.pos[cpu] = retired;
}

void note_phase_position(unsigned cpu, bool warmup, bool begin, uint64_t retired)
{
  if (warmup)
    return;
  auto& p = positions();
  p.grow(cpu);
  (begin ? p.from : p.to)[cpu] = retired;
}

void count_g5_rfo_at_position(unsigned cpu)
{
  auto& p = positions();
  p.grow(cpu);
  ++p.bins[cpu][p.pos[cpu] / position_bins()];
}

void print_position_bins()
{
  if (position_bins() == 0)
    return;
  const auto& p = positions();
  fmt::print("B3 POSITION BINS: {} instructions\n", position_bins());
  for (std::size_t cpu = 0; cpu < std::size(p.pos); ++cpu)
    fmt::print("CPU {} MEASURED POSITIONS: from {} to {}\n", cpu, p.from[cpu], p.to[cpu]);
  for (std::size_t cpu = 0; cpu < std::size(p.pos); ++cpu) {
    std::string line = fmt::format("CPU {} GEM5-RULE RFO EVENTS BY POSITION:", cpu);
    for (const auto& [k, n] : p.bins[cpu])
      line += fmt::format(" {}:{}", k, n);
    fmt::print("{}\n", line);
  }
}

bool dir_is_stale(uint64_t line, unsigned cpu)
{
  auto it = table().find(line);
  return it != table().end() && (it->second.stale & (uint32_t{1} << cpu)) != 0;
}

bool dir_present(uint64_t line, unsigned cpu, unsigned level)
{
  auto it = table().find(line);
  return it != table().end() && (it->second.presence & presence_bit(cpu, level)) != 0;
}

uint64_t dir_count_present(unsigned cpu, unsigned level)
{
  const uint64_t bit = presence_bit(cpu, level);
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    if (e.presence & bit)
      ++n;
  return n;
}

uint64_t dir_count_view_order_violations()
{
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    if ((e.g5 & ~e.bounded) != 0 || (e.bounded & ~e.protocol) != 0)
      ++n;
  return n;
}

uint64_t dir_count_view_order_by_silent_relisting()
{
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    if ((e.g5 & ~e.bounded) != 0 && (e.g5 & ~e.bounded & ~e.g5_silent) == 0 && (e.bounded & ~e.protocol) == 0)
      ++n;
  return n;
}

uint64_t dir_count_gone_without_copy()
{
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    if ((e.gone & ~cores_of(e.presence)) != 0)
      ++n;
  return n;
}

uint64_t dir_count_g5i_outside_g5()
{
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    if ((e.g5i & ~e.g5) != 0)
      ++n;
  return n;
}

uint64_t dir_count_stale_holders()
{
  uint64_t n = 0;
  for (const auto& [line, e] : table())
    n += static_cast<uint64_t>(__builtin_popcount(cores_of(e.presence) & e.stale));
  return n;
}
}
