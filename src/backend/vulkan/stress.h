// Vulkan load for --stability. Worker threads use one device at the same time and check every result.
#pragma once
#include "backend/vulkan/vk.h"
#include "harness/stress_pool.h"

double usedGpuMemoryMB(const Vk&);                       // of this process; -1 without VK_EXT_memory_budget
double freeGpuMemory(const Vk&);                         // bytes in the largest device-local heap; -1 likewise

class Stress {
public:
    struct Block { Buf mem; uint32_t seed = 0; std::mutex lock; };
    struct Held { std::unique_ptr<Env> env; std::vector<std::unique_ptr<Block>> blocks; std::atomic<size_t> next{0}; };   // --fill-memory
    explicit Stress(Vk&);                                // measures the GPU, then starts the workers
    StressState state() const { return pool_->state(); }
    void stop() { pool_->stop(); }
    struct Load { uint32_t rounds = 16, cubes = 64; std::array<std::vector<uint32_t>, 4> hash; std::array<uint64_t, 4> picture{}; };
private:
    void hold(Vk&);
    Load load_; Held held_; std::unique_ptr<StressPool> pool_;       // the pool goes first: its threads use the others
};
