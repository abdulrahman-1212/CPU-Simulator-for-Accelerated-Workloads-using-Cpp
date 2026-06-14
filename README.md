# ⚙️ AccelSim-CPP: Microarchitectural CPU Simulator for Accelerated Workloads

A lightweight, trace-driven, microarchitectural CPU simulator built in modern C++. Designed specifically to model, profile, and optimize **accelerated workloads** (e.g., SIMD vector operations, Matrix Multiply-Accumulate, and AI inference kernels), AccelSim-CPP bridges the gap between high-level algorithm design and low-level hardware realities.

Unlike full-system emulators, this tool focuses on **performance bottleneck analysis**, explicitly modeling the "Memory Wall," cache hierarchies, and heterogeneous execution units to help engineers understand the trade-offs between compute and data movement.

---

## ✨ Key Features

- **Heterogeneous Execution Units**: Models Scalar ALUs, N-lane SIMD/Vector Units, and dedicated Matrix MAC units to simulate modern CPU accelerator extensions (e.g., AVX-512, AMX).
- **Realistic Byte-Addressable Memory**: Utilizes a type-safe, templated memory subsystem (`std::vector<uint8_t>`) that accurately models latency, bandwidth limits (bytes/cycle), and alignment penalties.
- **Custom Accelerated ISA**: A simplified, RISC-V-inspired instruction set featuring specialized opcodes for vector loads/stores (`VLOAD`, `VSTORE`) and fused operations (`MMACC`).
- **Performance Profiling & Metrics**: Built-in hardware performance counters tracking total cycles, memory bandwidth saturation, cache behavior, and Vector Unit Utilization %.
- **Trace-Driven Architecture**: Designed to ingest execution traces (or programmatically defined workloads), making it ideal for testing specific algorithmic bottlenecks without the overhead of full OS simulation.

---

## 🏗️ Architecture Overview

The simulator is modularly designed into four core components:

1. **Instruction Set Architecture (ISA)**: Defines the opcodes and instruction formats for scalar, vector, and matrix operations.
2. **Memory System**: A configurable memory hierarchy model that enforces strict bandwidth limits and latency penalties, preventing unrealistic "infinite bandwidth" assumptions.
3. **Execution Units**: Decoupled units for Scalar logic, Vector processing (with configurable lane widths), and Matrix operations, each with distinct cycle-cost models.
4. **CPU Core**: The orchestrator that fetches, decodes, and dispatches instructions to the appropriate execution unit, tracking the global cycle count.

---

## 🚀 Getting Started

### Prerequisites
- A modern C++ compiler (GCC 9+ or Clang 10+) with C++17 support.
- CMake (optional, but recommended for larger builds).

### Build Instructions
Compile the simulator with optimizations enabled to ensure the simulator's own overhead does not skew the conceptual modeling:

```bash
# Standard build
g++ -std=c++17 -O3 -Wall -Wextra simulator.cpp -o accel_sim

# Or using CMake
mkdir build && cd build
cmake ..
make
```

### Basic Usage
The simulator can be driven programmatically or via a trace file. Here is a conceptual example of defining a **SAXPY** (Single-Precision A·X Plus Y) workload:

```cpp
// 1. Initialize Memory: 1MB capacity, 10-cycle latency, 32 bytes/cycle bandwidth
MemorySystem mem(1024 * 1024, 10, 32);
CPU cpu(mem);

// 2. Define the accelerated workload
std::vector<Instruction> workload = {
    {OpCode::VLOAD,  1, 0, 0, 0x1000, 16}, // Load 16 floats into V1
    {OpCode::VLOAD,  2, 0, 0, 0x2000, 16}, // Load 16 floats into V2
    {OpCode::VMUL,   3, 1, 1, 0, 16},      // V3 = V1 * V1 (SIMD Multiply)
    {OpCode::VADD,   4, 3, 2, 0, 16},      // V4 = V3 + V2 (SIMD Add)
    {OpCode::HALT,   0, 0, 0, 0, 0}
};

// 3. Execute and Profile
cpu.loadProgram(workload);
cpu.run();
```

---

## 📊 Performance Profiling Output

Upon completion, the simulator outputs a detailed breakdown of hardware utilization, helping identify whether a workload is **compute-bound** or **memory-bound**:

```text
--- Simulation Complete ---
Total Cycles:                 42
Memory Reads (bytes):         128
Memory Writes (bytes):        0
Vector Unit Ops Executed:     2
Vector Elements Processed:    32
Estimated Vector Utilization: 95.24%
Memory Bandwidth Saturation:  High
```

---

## 🛠️ Extending the Simulator (Roadmap)

This codebase is designed as a foundation for deeper systems research. Planned and supported extensions include:

- [ ] **Out-of-Order (OoO) Execution**: Implementing a Reorder Buffer (ROB) and Reservation Stations to model instruction-level parallelism (ILP) and hide memory latency.
- [ ] **Advanced Cache Modeling**: Upgrading the memory system to a Set-Associative Cache with LRU replacement policies and hardware stream prefetchers.
- [ ] **AVX-VNNI / INT4 Intrinsics**: Adding cycle-accurate models for quantized matrix math, simulating the exact throughput of modern AI accelerator instructions.
- [ ] **ChampSim Integration**: Adapting the frontend to parse standard DynamoRIO or Pin traces for real-world application profiling.

---

## 🤝 Contributing

Contributions, bug reports, and feature requests are highly welcome! If you are using this for academic research or ML systems optimization, please feel free to open an Issue or Pull Request. 

Areas of high interest:
- Implementing realistic cache replacement policies.
- Adding support for multi-core / NUMA memory topologies.
- Writing parsers for standard microarchitectural trace formats.

---

## 📜 License

This project is released under the **MIT License**. See the `LICENSE` file for details. 

*Built to demystify the hardware realities of modern machine learning and high-performance computing.*