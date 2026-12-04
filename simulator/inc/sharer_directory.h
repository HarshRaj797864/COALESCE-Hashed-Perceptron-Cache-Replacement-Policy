// Sharer directory for the private caches: which cores hold each line, so a store can invalidate the other copies.
#ifndef SHARER_DIRECTORY_H
#define SHARER_DIRECTORY_H

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>

namespace champsim::coherence
{
inline constexpr unsigned dir_levels = 3;
inline constexpr unsigned dir_max_cpus = 21;

enum class dir_req { read, store, writeback };

struct dir_lookup {
  uint32_t presence_others = 0;
  uint32_t protocol_others = 0;
  uint32_t bounded_others = 0;
  uint32_t g5_others = 0;
  bool g5_relisted = false;
  bool g5_excl_others = false;
  uint32_t g5i_others = 0;
  bool g5i_gone = false;
};

void dir_llc_fill(uint64_t line);
unsigned dir_llc_evict(uint64_t line);

bool inclusive_view();
bool dir_private_read_hit(uint64_t line, unsigned cpu);
uint64_t dir_count_gone_without_copy();
uint64_t dir_count_g5i_outside_g5();

uint64_t dir_count_view_order_violations();
uint64_t dir_count_view_order_by_silent_relisting();

std::pair<int, int> private_cache_of(const std::string& name);

void dir_register_private_cache(unsigned cpu, unsigned level, std::function<void(uint64_t)> invalidate);
unsigned dir_registered_private_caches();

void set_private_coherence(unsigned level);
unsigned private_coherence();

void set_coherence_latency(unsigned cycles);
unsigned coherence_latency();

void set_rmw_as_rfo(bool on);
bool rmw_as_rfo();

dir_lookup dir_peek(uint64_t line, unsigned cpu);

void dir_fill(uint64_t line, unsigned cpu, unsigned level);
void dir_evict(uint64_t line, unsigned cpu, unsigned level);

dir_lookup dir_llc_request(uint64_t line, unsigned cpu, dir_req kind);

dir_lookup dir_private_ownership_hit(uint64_t line, unsigned cpu);

bool dir_is_stale(uint64_t line, unsigned cpu);

std::FILE* dir_event_log();

uint64_t position_bins();
void note_position(unsigned cpu, uint64_t retired);
void note_phase_position(unsigned cpu, bool warmup, bool begin, uint64_t retired);
void count_g5_rfo_at_position(unsigned cpu);
void print_position_bins();

bool dir_present(uint64_t line, unsigned cpu, unsigned level);
uint64_t dir_count_present(unsigned cpu, unsigned level);
uint64_t dir_count_stale_holders();
}

#endif
