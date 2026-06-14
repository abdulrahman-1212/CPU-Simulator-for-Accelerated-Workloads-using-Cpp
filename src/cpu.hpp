#ifndef CPU_HPP
#define CPU_HPP

#include <iostream>
#include <vector>
#include <unordered_map>
#include <iomanip>
#include "memory.hpp"
#include "vector_unit.hpp"

enum class OpCode {
    LOAD,       // load a scalar from memory to scalar register   
    STORE,      // store from scalar register to memory
    ADD,        // scalar addition
    VLOAD,      // load vector from memory
    VADD,       // vector addition
    VMUL,       // vector multiply
    MMACC,      // Matrix multiply-accumulate
    HALT
};

struct Instruction {
    OpCode op;
    int dest_reg;
    int src1_reg;
    int src2_reg;           // source register 2 or memory address offset
    int immediate;          // for addresses or scalar immediates
    int vector_len;         // number of elements for vector operations
};

class CPU {
public:
    CPU(MemorySystem& mem) : memory(mem) {}

    void loadProgram(const std::vector<Instruction>& program) {
        this->program = program;
        pc = 0;
    }

    void run() {
        std::cout << "Starting simulation...\n";
        int total_cycles = 0;

        while (pc < program.size()) {
            const Instruction& inst = program[pc];
            int cycles_for_this_inst = 1; // Base fetch/decode cycle

            switch (inst.op) {
                case OpCode::LOAD: {
                    // Fixed: Use memory.load instead of non-existent memory.read
                    float data = memory.load<float>(inst.immediate);
                    scalar_regs[inst.dest_reg] = data;
                    break;
                }
                case OpCode::VLOAD: {
                    // Fixed: Use memory.load_vector
                    std::vector<float> data = memory.load_vector<float>(inst.immediate, inst.vector_len);
                    vector_regs[inst.dest_reg] = data;
                    break;
                }
                case OpCode::VADD: {
                    std::vector<float> result;
                    cycles_for_this_inst += vector_unit.execute_vadd(
                        vector_regs[inst.src1_reg], 
                        vector_regs[inst.src2_reg], 
                        result, 
                        inst.vector_len
                    );
                    vector_regs[inst.dest_reg] = result;
                    break;
                }
                case OpCode::VMUL: {
                    std::vector<float> result;
                    cycles_for_this_inst += vector_unit.execute_vmul(
                        vector_regs[inst.src1_reg], 
                        vector_regs[inst.src2_reg], 
                        result, 
                        inst.vector_len
                    );
                    vector_regs[inst.dest_reg] = result;
                    break;
                }
                case OpCode::MMACC: {
                    cycles_for_this_inst += 64; // Simulated heavy compute
                    break;
                }
                case OpCode::HALT:
                    std::cout << "Halt instruction reached.\n";
                    pc++;
                    continue;
                default:
                    std::cerr << "Unknown opcode!\n";
                    return;
            }

            total_cycles += cycles_for_this_inst;
            pc++;
        }

        printStats(total_cycles);
    }

private:
    void printStats(int total_cycles) {
        std::cout << "\n--- Simulation Complete ---\n";
        std::cout << "Total Cycles: " << total_cycles << "\n";
        std::cout << "Memory Reads (bytes): " << memory.stats.memory_reads << "\n";
        std::cout << "Memory Writes (bytes): " << memory.stats.memory_writes << "\n";
        std::cout << "Vector Unit Ops: " << vector_unit.stats.operations_executed << "\n";
        std::cout << "Vector Elements Processed: " << vector_unit.stats.elements_processed << "\n";
        
        float vec_utilization = (total_cycles > 0) ? 
            (float)vector_unit.stats.elements_processed / (total_cycles * 8.0f) * 100.0f : 0.0f;
        std::cout << "Estimated Vector Unit Utilization: " << std::fixed << std::setprecision(2) << vec_utilization << "%\n";
    }

    std::vector<Instruction> program;
    size_t pc = 0;
    
    std::unordered_map<int, float> scalar_regs;
    std::unordered_map<int, std::vector<float>> vector_regs;
    
    MemorySystem& memory;
    VectorUnit vector_unit;
};

#endif // CPU_HPP