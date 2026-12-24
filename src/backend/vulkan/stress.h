// Vulkan load for --stability. Worker threads use one device at the same time and check every result.
#pragma once
#include "backend/vulkan/vk.h"
#include "harness/stress_pool.h"

class Stress {
public:
    explicit Stress(Vk&);                                // measures the GPU, then starts the workers
    StressState state() const { return pool_->state(); }
    void stop() { pool_->stop(); }
    struct Load { uint32_t rounds = 16, cubes = 64; std::array<std::vector<uint32_t>, 4> hash; std::array<uint64_t, 4> picture{}; };
private:
    Load load_; std::unique_ptr<StressPool> pool_;       // the pool goes first: its threads read the load
};
