// Synchronised replay: a core waits at a sync record until the release it depends on has retired.
#ifndef SYNC_REPLAY_H
#define SYNC_REPLAY_H

#include <cstdint>
#include <functional>
#include <string>

namespace champsim::sync
{
inline constexpr uint64_t MAGIC = 0x53594E4353594E43ULL;
inline constexpr uint64_t KIND_RELEASE = 1;
inline constexpr uint64_t KIND_ACQUIRE = 2;
inline constexpr uint64_t KIND_BASE = 3;

void set_base(uint64_t first_release_id);
bool released(uint64_t id);
void release(unsigned cpu, uint64_t id);

void note_acquire(unsigned cpu);
void note_stall(unsigned cpu);
uint64_t take_stall_cycles(unsigned cpu);

bool active();
void print_stats();

void set_mutex_order(const std::string& mode);
bool mutex_timing();
void note_mutex_record(uint64_t mutex);
bool mutex_ready(unsigned cpu, uint64_t mutex);
void mutex_take(unsigned cpu, uint64_t mutex, bool ordered);
void mutex_release(unsigned cpu, uint64_t mutex);
void note_mutex_stall(unsigned cpu);
void note_mutex_wait(unsigned cpu, uint64_t mutex, bool measured);
void note_mutex_taken(unsigned cpu, bool measured);
void print_state();

void set_lock_word(const std::string& mode);
bool lock_word_request();
bool mutex_contended(unsigned cpu, uint64_t mutex);
void note_lock_word_request(unsigned cpu, bool measured);

void register_l1d_pending(unsigned cpu, std::function<bool()> has_pending_writes);
bool l1d_pending_writes(unsigned cpu);

void set_lead_limit(uint64_t delta);
uint64_t lead_limit();
bool lead_check(unsigned cpu, uint64_t pos);
void note_lead(unsigned cpu, bool waiting, bool held, bool measured);
void set_done(unsigned cpu, bool done);
}

#endif
