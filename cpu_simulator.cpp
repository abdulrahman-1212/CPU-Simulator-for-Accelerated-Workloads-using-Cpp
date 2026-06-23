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
    std::vector<Instruction> workload = {
        // Load scalar 'a'
        {OpCode::LOAD, 0, 0, 0, 1000, 1}, 
        
        // --- Independent Vector Loads ---
        // The OoO engine will place these in the Reservation Station.
        // Because they are independent, they can be issued back-to-back to the memory unit.
        {OpCode::VLOAD, 1, 0, 0, 2000, 32}, // Load X1 (Addresses 2000 -> 2124)
        {OpCode::VLOAD, 2, 0, 0, 3000, 32}, // Load Y1 (Addresses 3000 -> 3124)
        {OpCode::VLOAD, 5, 0, 0, 4000, 32}, // Load X2 (Addresses 4000 -> 4124)
        {OpCode::VLOAD, 6, 0, 0, 5000, 32}, // Load Y2 (Addresses 5000 -> 5124)
        
        // --- Independent Vector Operations ---
        // These depend on the loads above, but notice we have two independent chains:
        // Chain 1: X1 -> VMUL -> VADD
        // Chain 2: X2 -> VMUL -> VADD
        // The OoO engine can execute Chain 1 and Chain 2 in parallel!
        {OpCode::VMUL, 3, 1, 1, 0, 32},     // V3 = X1 * X1
        {OpCode::VMUL, 7, 5, 5, 0, 32},     // V7 = X2 * X2
        
        {OpCode::VADD, 4, 3, 2, 0, 32},     // V4 = V3 + Y1
        {OpCode::VADD, 8, 7, 6, 0, 32},     // V8 = V7 + Y2
        
        // Halt execution
        {OpCode::HALT, 0, 0, 0, 0, 0}
    };

    cpu.loadProgram(workload);
    cpu.run();

    return 0;
}