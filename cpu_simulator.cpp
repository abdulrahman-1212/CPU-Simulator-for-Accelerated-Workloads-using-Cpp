#include <iostream>
#include <vector>
#include "src/cpu.hpp" // Ensure this points to your updated cpu.hpp and memory.hpp

int main() {
    // =====================================================================
    // 1. Initialize Memory with Cache & Hardware Prefetcher
    // =====================================================================
    CacheConfig cache_cfg;
    cache_cfg.line_size_bytes = 64;         // Standard 64-byte cache line
    cache_cfg.associativity_ways = 4;       // 4-way set associative
    cache_cfg.total_size_bytes = 16384;     // 16KB L1 Cache
    cache_cfg.hit_latency_cycles = 4;       // 4 cycles on a cache hit
    cache_cfg.miss_penalty_cycles = 100;    // 100 cycles on a cache miss
    cache_cfg.prefetch_ahead_distance = 2;  // Prefetch 2 lines ahead on stride detection

    // 1MB main memory capacity
    MemorySystem mem(1024 * 1024, cache_cfg);
    CPU cpu(mem);

    // =====================================================================
    // 2. Initialize Data in Memory
    // =====================================================================
    // We use mem.store to place data into the cache/memory before execution.
    mem.store<float>(1000, 2.5f); // scalar 'a'
    
    // Initialize Vector arrays (32 elements each = 128 bytes)
    // 32 floats = 128 bytes = exactly TWO 64-byte cache lines.
    for (int i = 0; i < 32; ++i) {
        mem.store<float>(2000 + i * 4, 1.0f + i);  // Array X1
        mem.store<float>(3000 + i * 4, 10.0f);     // Array Y1
        mem.store<float>(4000 + i * 4, 2.0f + i);  // Array X2
        mem.store<float>(5000 + i * 4, 20.0f);     // Array Y2
    }

    // =====================================================================
    // 3. Define an Accelerated Workload with ILP
    // =====================================================================
        // =====================================================================
    // 3. STRESS TEST: Flooding the Reservation Stations (ILP)
    // =====================================================================
    std::vector<Instruction> stress_workload;
    
    // Phase 1: Issue 20 independent VLOADs to flood the memory pipeline
    // We use registers 0-19. Each loads 32 elements from a unique address.
    for (int i = 0; i < 20; ++i) {
        stress_workload.push_back({OpCode::VLOAD, i, 0, 0, 10000 + (i * 1000), 32});
    }
    
    // Phase 2: Issue 20 independent VADDs (Depends on Phase 1)
    // Once VLOAD 'i' finishes, this VADD can immediately execute!
    for (int i = 0; i < 20; ++i) {
        stress_workload.push_back({OpCode::VADD, i + 20, i, i, 0, 32});
    }
    
    // Phase 3: Issue 20 independent VMULs (Also depends on Phase 1)
    // The OoO engine will see that BOTH the VADD and VMUL are ready 
    // at the exact same time, and will dispatch them back-to-back!
    for (int i = 0; i < 20; ++i) {
        stress_workload.push_back({OpCode::VMUL, i + 40, i, i, 0, 32});
    }

    // Halt execution
    stress_workload.push_back({OpCode::HALT, 0, 0, 0, 0, 0});

    cpu.loadProgram(stress_workload);
    cpu.run();
    
    return 0;
}