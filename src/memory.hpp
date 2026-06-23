#ifndef MEMORY_HPP
#define MEMORY_HPP

#include <vector>
#include <cstdint>
#include <stdexcept>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <iostream>


// Configuration & Utilities
struct CacheConfig {
    size_t line_size_bytes = 64;     // Standard 64-byte cache line
    size_t associativity_ways = 4;   // 4-way set associative
    size_t total_size_bytes = 16384; // 16KB Cache
    
    int hit_latency_cycles = 4;      // Latency on a cache hit
    int miss_penalty_cycles = 100;   // Latency to fetch from main memory
    int prefetch_ahead_distance = 2; // Number of lines to prefetch ahead
};

inline size_t log2(size_t val) {
    size_t log = 0;
    while (val >>= 1) ++log;
    return log;
}


// Hardware Stream Prefetcher
class StreamPrefetcher {
public:
    StreamPrefetcher(const CacheConfig& cfg) : config(cfg) {}

    // Called on every cache access. Returns a list of addresses to prefetch.
    std::vector<uintptr_t> on_access(uintptr_t address, const CacheConfig& cfg) {
        std::vector<uintptr_t> prefetches;
        if (!config.line_size_bytes) return prefetches;

        uintptr_t line_addr = address & ~(config.line_size_bytes - 1);
        int stride = line_addr - last_line_addr;

        // Detect positive or negative stride patterns
        if (stride != 0 && stride <= config.line_size_bytes * 4) {
            confidence++;
            if (confidence >= 2) { // Trigger after 2 consistent strides
                for (int i = 1; i <= config.prefetch_ahead_distance; ++i) {
                    uintptr_t target = line_addr + (stride * i);
                    if (target != line_addr) { // Don't prefetch the demand line
                        prefetches.push_back(target);
                    }
                }
            }
        } else {
            confidence = std::max(0, confidence - 2); // Reset confidence on break
        }

        last_line_addr = line_addr;
        return prefetches;
    }

private:
    CacheConfig config;
    uintptr_t last_line_addr = 0;
    int confidence = 0;
};


// Set-Associative Cache Line & Set
struct CacheLine {
    std::vector<uint8_t> data;
    uintptr_t tag = 0;
    bool valid = false;
    bool dirty = false;
    uint64_t lru_counter = 0; // Lower is more recent
};

struct CacheSet {
    std::vector<CacheLine> ways;
};


// Set-Associative Cache (Write-Back)
class Cache {
public:
    Cache(const CacheConfig& cfg, std::vector<uint8_t>& backing_memory)
        : config(cfg), memory(backing_memory), global_tick(0) {
        
        size_t num_sets = config.total_size_bytes / (config.line_size_bytes * config.associativity_ways);
        if (num_sets == 0) throw std::invalid_argument("Cache size too small for given line/way size");
        
        sets.resize(num_sets);
        block_offset_bits = log2(config.line_size_bytes);
        index_bits = log2(num_sets);
        tag_mask = ~(config.line_size_bytes - 1) >> index_bits;
        
        for (auto& set : sets) {
            set.ways.resize(config.associativity_ways);
            for (auto& way : set.ways) {
                way.data.resize(config.line_size_bytes, 0);
            }
        }
    }

    // Access cache for reading. Returns true on hit, false on miss.
    bool read(uintptr_t address, void* out, size_t size) {
        if (size > config.line_size_bytes) return false; // Cross-line reads unsupported in single op
        
        size_t set_idx = (address >> block_offset_bits) & (sets.size() - 1);
        uintptr_t tag = address >> (block_offset_bits + index_bits);
        CacheSet& set = sets[set_idx];

        // 1. Probe for hit
        for (auto& way : set.ways) {
            if (way.valid && way.tag == tag) {
                update_lru(set, &way);
                std::memcpy(out, &way.data[address & (config.line_size_bytes - 1)], size);
                return true; // HIT
            }
        }

        // 2. Handle Miss
        allocate_line(set_idx, tag);
        CacheLine& line = get_line(set_idx, tag);
        std::memcpy(out, &line.data[address & (config.line_size_bytes - 1)], size);
        return false; // MISS
    }

    // Access cache for writing. Returns true on hit, false on miss.
    bool write(uintptr_t address, const void* in, size_t size) {
        if (size > config.line_size_bytes) return false;

        size_t set_idx = (address >> block_offset_bits) & (sets.size() - 1);
        uintptr_t tag = address >> (block_offset_bits + index_bits);
        CacheSet& set = sets[set_idx];

        // 1. Probe for hit
        for (auto& way : set.ways) {
            if (way.valid && way.tag == tag) {
                update_lru(set, &way);
                way.dirty = true;
                std::memcpy(&way.data[address & (config.line_size_bytes - 1)], in, size);
                return true; // HIT
            }
        }

        // 2. Handle Miss (Write-Allocate)
        allocate_line(set_idx, tag);
        CacheLine& line = get_line(set_idx, tag);
        line.dirty = true;
        std::memcpy(&line.data[address & (config.line_size_bytes - 1)], in, size);
        return false; // MISS
    }

    // Prefetch specific line. Does NOT update LRU (to prevent prefetches from evicting demand data).
    void prefetch(uintptr_t line_addr) {
        size_t set_idx = (line_addr >> block_offset_bits) & (sets.size() - 1);
        uintptr_t tag = line_addr >> (block_offset_bits + index_bits);
        CacheSet& set = sets[set_idx];

        for (auto& way : set.ways) {
            if (way.valid && way.tag == tag) return; // Already in cache
        }

        allocate_line(set_idx, tag, true); // is_prefetch = true
    }

private:
    CacheConfig config;
    std::vector<uint8_t>& memory; // Reference to main backing memory
    std::vector<CacheSet> sets;
    size_t block_offset_bits;
    size_t index_bits;
    uintptr_t tag_mask;
    uint64_t global_tick;

    void update_lru(CacheSet& set, CacheLine* line) {
        line->lru_counter = global_tick++;
    }

    CacheLine& get_line(size_t set_idx, uintptr_t tag) {
        for (auto& way : sets[set_idx].ways) {
            if (way.valid && way.tag == tag) return way;
        }
        throw std::runtime_error("Line not found in cache during get_line!");
    }

    void allocate_line(size_t set_idx, uintptr_t tag, bool is_prefetch = false) {
        CacheSet& set = sets[set_idx];
        uintptr_t line_addr = (tag << (block_offset_bits + index_bits)) | (set_idx << block_offset_bits);

        // BUG FIX #4: The original LRU victim search was broken in two ways:
        //   1. The first loop had a dead branch that never assigned `victim` for valid ways.
        //   2. The fallback condition `!victim || victim->valid` entered the LRU search even
        //      when `victim` already pointed at a valid invalid-way (found by the first loop),
        //      overwriting it with a potentially wrong LRU result.
        // Fixed: one clean pass — prefer any invalid way, else pick the true LRU (highest counter).
        CacheLine* victim = nullptr;
        for (auto& way : set.ways) {
            if (!way.valid) { victim = &way; break; } // prefer free slot
        }
        if (!victim) {
            // All ways valid: evict the least-recently-used (highest lru_counter = oldest access)
            victim = &set.ways[0];
            for (auto& way : set.ways) {
                if (way.lru_counter > victim->lru_counter) victim = &way;
            }
        }

        // Write-back if dirty
        if (victim->valid && victim->dirty) {
            uintptr_t victim_addr = (victim->tag << (block_offset_bits + index_bits)) | (set_idx << block_offset_bits);
            if (victim_addr + config.line_size_bytes <= memory.size()) {
                std::memcpy(&memory[victim_addr], victim->data.data(), config.line_size_bytes);
            }
        }

        // Fetch new line from memory
        if (line_addr + config.line_size_bytes <= memory.size()) {
            std::memcpy(victim->data.data(), &memory[line_addr], config.line_size_bytes);
        } else {
            std::fill(victim->data.begin(), victim->data.end(), 0); // Out of bounds fill with 0
        }

        victim->tag = tag;
        victim->dirty = false;
        victim->valid = true;
        
        // Only update LRU if it's an actual demand access
        if (!is_prefetch) {
            update_lru(set, victim);
        } else {
            // Give prefetches a slightly lower priority than existing lines
            // by assigning them a mid-range counter
            victim->lru_counter = global_tick - (global_tick / 2); 
        }
    }
};

// ==============================================================================
// Upgraded Memory System (Facade)
// ==============================================================================

class MemorySystem {
public:
    // Default constructor keeps old basic behavior
    MemorySystem(size_t capacity_bytes, int latency_cycles, int bandwidth_bpc)
        : capacity(capacity_bytes),
          latency(latency_cycles),
          bandwidth(bandwidth_bpc),
          cache_config({0, 0, 0, latency_cycles, latency_cycles, 0}), // 0 size disables cache
          cache(cache_config, memory),
          prefetcher(cache_config) {
            memory.resize(capacity, 0x00);
          }

    // New constructor to enable the Cache & Prefetcher
    MemorySystem(size_t capacity_bytes, CacheConfig cache_cfg)
        : capacity(capacity_bytes),
          latency(0), // Latency is now handled by cache config
          bandwidth(0),
          cache_config(cache_cfg),
          cache(cache_cfg, memory),
          prefetcher(cache_config) {
          memory.resize(capacity, 0x00); }

    template <typename T>
    T load(uintptr_t address) {
        if (address + sizeof(T) > capacity) throw std::out_of_range("Memory access out of bounds!");
        if (address % alignof(T) != 0) throw std::runtime_error("Unaligned memory access!");

        // Trigger hardware prefetcher
        if (cache_config.total_size_bytes > 0) {
            for (uintptr_t pf_addr : prefetcher.on_access(address, cache_config)) {
                if (pf_addr + cache_config.line_size_bytes <= capacity) {
                    cache.prefetch(pf_addr);
                }
            }
        }

        T result;
        bool hit;
        if (cache_config.total_size_bytes > 0) {
            hit = cache.read(address, &result, sizeof(T));
            cycles_waited += hit ? cache_config.hit_latency_cycles : cache_config.miss_penalty_cycles;
        } else {
            // Fallback to flat memory if cache is disabled
            hit = false;
            cycles_waited += latency + std::ceil(static_cast<double>(sizeof(T)) / bandwidth);
            std::memcpy(&result, &memory[address], sizeof(T));
        }

        stats.memory_reads += sizeof(T);
        stats.cache_hits += (hit ? sizeof(T) : 0);
        stats.cache_misses += (hit ? 0 : sizeof(T));
        return result;
    }

    template <typename T>
    void store(uintptr_t address, T value) {
        if (address + sizeof(T) > capacity) throw std::out_of_range("Memory access out of bounds!");

        bool hit;
        if (cache_config.total_size_bytes > 0) {
            hit = cache.write(address, &value, sizeof(T));
            cycles_waited += hit ? cache_config.hit_latency_cycles : cache_config.miss_penalty_cycles;
        } else {
            hit = false;
            cycles_waited += latency + std::ceil(static_cast<double>(sizeof(T)) / bandwidth);
            std::memcpy(&memory[address], &value, sizeof(T));
        }

        stats.memory_writes += sizeof(T);
        stats.cache_hits += (hit ? sizeof(T) : 0);
        stats.cache_misses += (hit ? 0 : sizeof(T));
    }

    template <typename T>
    std::vector<T> load_vector(uintptr_t address, int num_elements) {
        std::vector<T> result(num_elements);
        for (int i = 0; i < num_elements; ++i) {
            result[i] = load<T>(address + i * sizeof(T));
        }
        return result;
    }

    // Optional: Flush cache to backing memory (simulates context switch or fence)
    void flush() {
        // A real flush would iterate over sets and write back dirty lines.
        // Kept as a stub for API completeness.
    }

    int getTotalCycles() const { return cycles_waited; }

    struct Stats {
        size_t memory_reads = 0;
        size_t memory_writes = 0;
        size_t cache_hits = 0;
        size_t cache_misses = 0;
        
        double get_hit_rate() const {
            size_t total = cache_hits + cache_misses;
            return total == 0 ? 0.0 : (static_cast<double>(cache_hits) / total);
        }
    } stats;

private:
    std::vector<uint8_t> memory;
    size_t capacity;
    int latency;    // Only used if cache is disabled
    int bandwidth;  // Only used if cache is disabled
    CacheConfig cache_config;
    Cache cache;
    StreamPrefetcher prefetcher;

    int cycles_waited = 0;
};

#endif // MEMORY_HPP