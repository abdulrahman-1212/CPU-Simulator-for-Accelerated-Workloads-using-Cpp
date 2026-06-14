#ifndef VECTOR_HPP
#define VECTOR_HPP

#include <vector>
#include <cmath>

class VectorUnit {
public:
    // Simulates an N-lane SIMD unit. 
    int execute_vadd(const std::vector<float>& a, const std::vector<float>& b, std::vector<float>& result, int lanes) {
        int cycles = std::ceil((float)lanes / 8.0f); // Assume 8-wide SIMD hardware
        result.resize(lanes);
        for (int i = 0; i < lanes; i++) {
            result[i] = a[i] + b[i];
        }
        stats.operations_executed++;
        stats.elements_processed += lanes;
        return cycles;
    }

    int execute_vmul(const std::vector<float>& a, const std::vector<float>& b, std::vector<float>& result, int lanes) {
        int cycles = std::ceil((float)lanes / 8.0f);
        result.resize(lanes);
        for (int i = 0; i < lanes; i++) {
            result[i] = a[i] * b[i];
        }
        stats.operations_executed++;
        stats.elements_processed += lanes;
        return cycles;
    }

    struct Stats {
        int operations_executed = 0;
        int elements_processed = 0;
    } stats;
};

#endif // VECTOR_HPP