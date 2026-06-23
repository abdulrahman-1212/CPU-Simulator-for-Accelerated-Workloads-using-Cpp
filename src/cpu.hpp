#ifndef CPU_HPP
#define CPU_HPP

#include <iostream>
#include <vector>
#include <unordered_map>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include "memory.hpp"
#include "vector_unit.hpp"

enum class OpCode {
    LOAD, STORE, ADD, VLOAD, VADD, VMUL, MMACC, HALT
};

struct Instruction {
    OpCode op;
    int dest_reg;
    int src1_reg;
    int src2_reg;           
    int immediate;          
    int vector_len;         
};

class CPU {
public:
    CPU(MemorySystem& mem) : memory(mem) {}

    void loadProgram(const std::vector<Instruction>& program) {
        this->program = program;
    }

    void run() {
        std::cout << "Starting Out-of-Order Simulation with Cache & Prefetcher...\n";
        
        // --- OoO Data Structures ---
        struct ROB_Entry {
            int rob_id;
            int pc;
            OpCode op;
            int dest_arch;
            bool is_vector;
            bool ready = false;
            float scalar_res;
            std::vector<float> vec_res;
        };

        struct RS_Entry {
            int rob_id;
            OpCode op;
            int dest_arch;
            bool is_vector;
            
            bool src1_ready, src2_ready;
            int src1_rob, src2_rob; 
            float src1_scalar, src2_scalar;
            std::vector<float> src1_vec, src2_vec;
            
            int immediate;
            int vector_len;
            
            bool executing = false;
            int finish_cycle = -1;
            int latency = 0; // Dynamically determined by Cache/Memory
        };

        std::unordered_map<int, ROB_Entry> rob; 
        std::vector<RS_Entry> rs;
        std::unordered_map<int, int> reg_status; 

        const int ROB_SIZE = 32;
        const int RS_SIZE = 32;
        
        int current_cycle = 0;
        int fetch_pc = 0;
        int commit_pc = 0;
        int next_rob_id = 0;
        int commit_rob_id = 0;
        
        int vfu_busy_until = 0; 

        while (commit_pc < program.size()) {
            
            // ==========================================
            // 1. COMMIT STAGE (In-order retirement)
            // ==========================================
            while (rob.count(commit_rob_id) && rob[commit_rob_id].ready && rob[commit_rob_id].pc == commit_pc) {
                auto& head = rob[commit_rob_id];
                if (head.op == OpCode::HALT) {
                    rob.erase(commit_rob_id);
                    commit_rob_id++;
                    commit_pc++;
                    break;
                }
                if (head.op != OpCode::STORE) {
                    if (head.is_vector) vector_regs[head.dest_arch] = head.vec_res;
                    else scalar_regs[head.dest_arch] = head.scalar_res;
                }
                if (reg_status[head.dest_arch] == head.rob_id) {
                    reg_status[head.dest_arch] = -1;
                }
                rob.erase(commit_rob_id);
                commit_rob_id++;
                commit_pc++;
            }

            // ==========================================
            // 2. WRITEBACK STAGE (Complete execution & broadcast)
            // ==========================================
            for (size_t i = 0; i < rs.size(); ++i) {
                if (rs[i].executing && current_cycle >= rs[i].finish_cycle) {
                    int r_id = rs[i].rob_id;
                    rob[r_id].ready = true;
                    
                    auto& entry = rs[i];
                    // Compute logic for ALU/Vector ops
                    if (entry.op == OpCode::ADD) {
                        rob[r_id].scalar_res = entry.src1_scalar + entry.src2_scalar;
                    } else if (entry.op == OpCode::VADD) {
                        vector_unit.execute_vadd(entry.src1_vec, entry.src2_vec, rob[r_id].vec_res, entry.vector_len);
                    } else if (entry.op == OpCode::VMUL) {
                        vector_unit.execute_vmul(entry.src1_vec, entry.src2_vec, rob[r_id].vec_res, entry.vector_len);
                    } 
                    // Note: LOAD, VLOAD, and STORE data/latency are already handled in the Issue stage!

                    // Broadcast result to other RS entries waiting on this ROB ID
                    for (auto& other : rs) {
                        if (other.src1_rob == r_id) {
                            other.src1_ready = true; other.src1_rob = -1;
                            if (other.is_vector) other.src1_vec = rob[r_id].vec_res;
                            else other.src1_scalar = rob[r_id].scalar_res;
                        }
                        if (other.src2_rob == r_id) {
                            other.src2_ready = true; other.src2_rob = -1;
                            if (other.is_vector) other.src2_vec = rob[r_id].vec_res;
                            else other.src2_scalar = rob[r_id].scalar_res;
                        }
                    }
                    rs[i].executing = false; 
                }
            }
            rs.erase(std::remove_if(rs.begin(), rs.end(), [](const RS_Entry& e){ 
                return e.finish_cycle != -1 && !e.executing; 
            }), rs.end());

            // ==========================================
            // 3. ISSUE STAGE (Dispatch to Functional Units & Memory)
            // ==========================================
            for (auto& entry : rs) {
                if (!entry.executing && entry.src1_ready && entry.src2_ready) {
                    if ((entry.op == OpCode::VADD || entry.op == OpCode::VMUL) && current_cycle < vfu_busy_until) {
                        continue; // Vector unit is busy
                    }

                    entry.executing = true;
                    
                    // --- DYNAMIC LATENCY CAPTURE ---
                    if (entry.op == OpCode::VADD || entry.op == OpCode::VMUL) {
                        entry.latency = std::ceil((float)entry.vector_len / 8.0f);
                        vfu_busy_until = current_cycle + 1; 
                    } 
                    else if (entry.op == OpCode::LOAD) {
                        int cycles_before = memory.getTotalCycles();
                        rob[entry.rob_id].scalar_res = memory.load<float>(entry.immediate);
                        entry.latency = memory.getTotalCycles() - cycles_before; // Captures Hit vs Miss latency
                    } 
                    else if (entry.op == OpCode::VLOAD) {
                        int cycles_before = memory.getTotalCycles();
                        rob[entry.rob_id].vec_res = memory.load_vector<float>(entry.immediate, entry.vector_len);
                        entry.latency = memory.getTotalCycles() - cycles_before; // Captures Prefetcher effects!
                    } 
                    else if (entry.op == OpCode::STORE) {
                        int cycles_before = memory.getTotalCycles();
                        memory.store<float>(entry.immediate, entry.src1_scalar);
                        entry.latency = memory.getTotalCycles() - cycles_before;
                    }
                    else if (entry.op == OpCode::ADD) {
                        entry.latency = 1;
                    }
                    else if (entry.op == OpCode::MMACC) {
                        entry.latency = 64;
                    }
                    
                    entry.finish_cycle = current_cycle + entry.latency;
                }
            }

            // ==========================================
            // 4. FETCH/DECODE STAGE (Rename & Dispatch)
            // ==========================================
            if (fetch_pc < program.size() && rob.size() < ROB_SIZE && rs.size() < RS_SIZE) {
                const auto& inst = program[fetch_pc];
                
                if (inst.op == OpCode::HALT) {
                    ROB_Entry rob_e;
                    rob_e.rob_id = next_rob_id;
                    rob_e.pc = fetch_pc;
                    rob_e.op = OpCode::HALT;
                    rob_e.ready = true; 
                    rob[next_rob_id++] = rob_e;
                    fetch_pc++;
                    continue;
                }

                int rob_id = next_rob_id++;
                ROB_Entry rob_e;
                rob_e.rob_id = rob_id;
                rob_e.pc = fetch_pc;
                rob_e.op = inst.op;
                rob_e.dest_arch = inst.dest_reg;
                rob_e.is_vector = (inst.op == OpCode::VLOAD || inst.op == OpCode::VADD || inst.op == OpCode::VMUL);
                rob[rob_id] = rob_e;
                
                RS_Entry rs_e;
                rs_e.rob_id = rob_id;
                rs_e.op = inst.op;
                rs_e.dest_arch = inst.dest_reg;
                rs_e.is_vector = rob_e.is_vector;
                rs_e.immediate = inst.immediate;
                rs_e.vector_len = inst.vector_len;
                
                rs_e.src1_ready = true; rs_e.src1_rob = -1;
                rs_e.src2_ready = true; rs_e.src2_rob = -1;

                auto resolve_src = [&](int arch_reg, bool is_vec, bool& ready, int& rob_out, float& s_out, std::vector<float>& v_out) {
                    auto it = reg_status.find(arch_reg);
                    if (it != reg_status.end() && it->second != -1) {
                        ready = false;
                        rob_out = it->second; 
                    } else {
                        ready = true;
                        rob_out = -1;
                        if (is_vec) v_out = vector_regs[arch_reg];
                        else s_out = scalar_regs[arch_reg];
                    }
                };

                if (inst.op == OpCode::ADD || inst.op == OpCode::VADD || inst.op == OpCode::VMUL || inst.op == OpCode::MMACC) {
                    resolve_src(inst.src1_reg, rob_e.is_vector, rs_e.src1_ready, rs_e.src1_rob, rs_e.src1_scalar, rs_e.src1_vec);
                    resolve_src(inst.src2_reg, rob_e.is_vector, rs_e.src2_ready, rs_e.src2_rob, rs_e.src2_scalar, rs_e.src2_vec);
                } else if (inst.op == OpCode::STORE) {
                    resolve_src(inst.src1_reg, false, rs_e.src1_ready, rs_e.src1_rob, rs_e.src1_scalar, rs_e.src1_vec);
                }

                if (inst.op != OpCode::STORE) {
                    reg_status[inst.dest_reg] = rob_id;
                }
                
                rs.push_back(rs_e);
                fetch_pc++;
            }

            current_cycle++;
            if (current_cycle > 1000000) {
                std::cerr << "Simulation deadlock or infinite loop!\n";
                break;
            }
        }
        printStats(current_cycle);
    }

private:
    void printStats(int total_cycles) {
        std::cout << "\n--- OoO Simulation Complete ---\n";
        std::cout << "Total Cycles: " << total_cycles << "\n";
        std::cout << "Memory Reads (bytes): " << memory.stats.memory_reads << "\n";
        std::cout << "Memory Writes (bytes): " << memory.stats.memory_writes << "\n";
        
        // --- NEW CACHE METRICS ---
        size_t total_accesses = memory.stats.cache_hits + memory.stats.cache_misses;
        if (total_accesses > 0) {
            std::cout << "Cache Hit Rate: " << std::fixed << std::setprecision(2) 
                      << (100.0 * memory.stats.cache_hits / total_accesses) << "%\n";
            std::cout << "Cache Hits (bytes): " << memory.stats.cache_hits << "\n";
            std::cout << "Cache Misses (bytes): " << memory.stats.cache_misses << "\n";
        }

        std::cout << "Vector Unit Ops: " << vector_unit.stats.operations_executed << "\n";
        std::cout << "Vector Elements Processed: " << vector_unit.stats.elements_processed << "\n";
        
        float vec_utilization = (total_cycles > 0) ?
            (float)vector_unit.stats.elements_processed / (total_cycles * 8.0f) * 100.0f : 0.0f;
        std::cout << "Estimated Vector Unit Utilization: " << std::fixed << std::setprecision(2) << vec_utilization << "%\n";
    }

    std::vector<Instruction> program;
    std::unordered_map<int, float> scalar_regs;
    std::unordered_map<int, std::vector<float>> vector_regs;
    MemorySystem& memory;
    VectorUnit vector_unit;
};

#endif // CPU_HPP