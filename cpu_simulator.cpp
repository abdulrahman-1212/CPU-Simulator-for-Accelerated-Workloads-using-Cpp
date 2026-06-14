#include <iostream>
#include <vector>
#include "src/cpu.hpp"

int main() {
    // 1. Initialize Memory: 1MB capacity, 10 cycle latency, 32 bytes/cycle bandwidth
    MemorySystem mem(1024 * 1024, 10, 32);
    CPU cpu(mem);

    // 2. Define an Accelerated Workload: SAXPY (Y = a * X + Y)
    std::vector<Instruction> workload = {
        // Load scalar 'a' from address 1000 (1000 is divisible by 4, so it's aligned for float)
        {OpCode::LOAD, 0, 0, 0, 1000, 1}, 
        
        // Load Vector X (length 16) from address 2000
        {OpCode::VLOAD, 1, 0, 0, 2000, 16},
        
        // Load Vector Y (length 16) from address 3000
        {OpCode::VLOAD, 2, 0, 0, 3000, 16},
        
        // Multiply X by X (dummy self-mul for demo)
        {OpCode::VMUL, 3, 1, 1, 0, 16}, 
        
        // Add to Y
        {OpCode::VADD, 4, 3, 2, 0, 16}, 
        
        // Halt execution
        {OpCode::HALT, 0, 0, 0, 0, 0}
    };

    cpu.loadProgram(workload);
    cpu.run();

    return 0;
}