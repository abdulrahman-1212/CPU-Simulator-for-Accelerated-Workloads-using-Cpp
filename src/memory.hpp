#ifndef MEMORY_HPP
#define MEMORY_HPP

#include <vector>
#include <cstdint>
#include <stdexcept>
#include <cmath>
#include <cstring>

class MemorySystem {
public:
    MemorySystem(size_t capacity_bytes, int latency_cycles, int bandwidth_bpc)
        : capacity(capacity_bytes),
          latency(latency_cycles),
          bandwidth(bandwidth_bpc) {
            memory.resize(capacity, 0x00);
        }

    template <typename T>
    T load(uintptr_t address) {
        if (address + sizeof(T) > capacity){
            throw std::out_of_range("Memory access out of bounds!");
        }
        // Check alignment
        if (address % alignof(T) != 0) { 
            throw std::runtime_error("Unaligned memory access!"); 
        }

        cycles_waited += latency + std::ceil(static_cast<double>(sizeof(T)) / bandwidth);
        stats.memory_reads += sizeof(T);

        T result;
        std::memcpy(&result, &memory[address], sizeof(T));
        return result;
    }

    template <typename T>
    void store(uintptr_t address, T value) {
        if (address + sizeof(T) > capacity) {
            throw std::out_of_range("Memory access out of bounds!");
        }

        cycles_waited += latency + std::ceil(static_cast<double>(sizeof(T)) / bandwidth);
        stats.memory_writes += sizeof(T);
        std::memcpy(&memory[address], &value, sizeof(T));
    }

    // Specialized vector loading
    template <typename T>
    std::vector<T> load_vector(uintptr_t address, int num_elements) {
        size_t bytes_to_read = num_elements * sizeof(T);
        if (address + bytes_to_read > capacity){
            throw std::out_of_range("Vector load out of bounds!");
        }

        cycles_waited += latency + std::ceil(static_cast<double>(bytes_to_read) / bandwidth);
        stats.memory_reads += bytes_to_read;
        
        std::vector<T> result(num_elements);
        std::memcpy(result.data(), &memory[address], bytes_to_read);
        return result;
    }

    int getTotalCycles() const { return cycles_waited; }

    struct Stats {
        size_t memory_reads = 0;   
        size_t memory_writes = 0;
    } stats;

private:
    std::vector<uint8_t> memory; // Fixed typo: was unint8_t
    size_t capacity;
    int latency;
    int bandwidth;          // bytes per cycle
    int cycles_waited = 0;
};

#endif // MEMORY_HPP