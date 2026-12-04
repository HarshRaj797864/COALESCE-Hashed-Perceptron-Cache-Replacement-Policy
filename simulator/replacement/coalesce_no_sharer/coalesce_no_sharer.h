// COALESCE ablation: the sharer-count feature removed.
#ifndef REPLACEMENT_COALESCE_NO_SHARER_H
#define REPLACEMENT_COALESCE_NO_SHARER_H

#include <vector>
#include <cstdint>
#include "cache.h"
#include "modules.h"

constexpr int CNS_TABLE_SIZE            = 2048;
constexpr int CNS_MAX_WEIGHT            = 127;
constexpr int CNS_MIN_WEIGHT            = -128;
constexpr int CNS_THRESHOLD             = 35;
constexpr int CNS_BLOOM_SIZE            = 1024;
constexpr int CNS_BLOOM_HASHES          = 3;
constexpr int CNS_BLOOM_RESET_THRESHOLD = 150;
constexpr int CNS_SAMPLING_MODULO       = 32;
constexpr int CNS_GHOST_CAPACITY        = 128;

struct CNS_GhostEntry {
    uint32_t packed;
    CNS_GhostEntry() : packed(0) {}
    CNS_GhostEntry(uint64_t tag, uint64_t pc, MESI_State state);
    bool is_valid() const;
    uint32_t get_pc_sig() const;
    uint32_t get_tag_partial() const;
    MESI_State get_state() const;
    bool matches(uint64_t tag) const;
};

class CNS_BloomFilter {
    std::vector<bool> bit_array;
    std::vector<CNS_GhostEntry> ghost_tags;
    int insert_count;
public:
    CNS_BloomFilter();
    void insert(uint64_t tag, uint64_t pc, MESI_State state);
    bool lookup(uint64_t tag, uint64_t& out_alloc_pc, MESI_State& out_state);
};

class CNS_Brain {
    std::vector<int> table0;
    std::vector<int> table1;
public:
    CNS_Brain();
    int get_hash0(uint64_t pc, MESI_State state);
    int get_hash1(uint64_t pc);
    int predict_raw(uint64_t pc, MESI_State state);
    void train(uint64_t pc, MESI_State state, bool positive, int current_vote);
};

class coalesce_no_sharer : public champsim::modules::replacement {
    CNS_Brain brain;
    std::vector<CNS_BloomFilter> ghosts;
    int set_bits = 0;
    std::vector<bool> is_sampled;

public:
    champsim::modules::cache_module* cache_ = nullptr;
    long NUM_WAY = 0;

    uint64_t sharer_hist[17] = {0};

    uint64_t stat_ghost_inserts = 0;
    uint64_t stat_ghost_hits = 0;
    uint64_t stat_detrains = 0;
    uint64_t stat_hit_trains = 0;

    explicit coalesce_no_sharer(champsim::modules::ModuleBuilder builder);

    void initialize_replacement() override {}

    long find_victim(uint32_t triggering_cpu, uint64_t instr_id, long set,
                     const champsim::cache_block* current_set,
                     champsim::address ip, champsim::address full_addr, access_type type) override;
    void replacement_cache_fill(uint32_t triggering_cpu, long set, long way, champsim::address full_addr, champsim::address ip, champsim::address victim_addr, access_type type) override;

    void update_replacement_state(uint32_t triggering_cpu, long set, long way,
                                  champsim::address full_addr, champsim::address ip,
                                  champsim::address victim_addr, access_type type, bool hit) override;

    void replacement_final_stats() override;
};

#endif
