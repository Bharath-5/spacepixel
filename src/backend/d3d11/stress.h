// Direct3D 11 load for --stability.
#pragma once
#include "backend/d3d11/dx.h"
#include "harness/stress_pool.h"

namespace dx {
double usedGpuMemoryMB(const Dx&);                       // of this process; -1 if unknown
double freeGpuMemory(const Dx&);                         // bytes; -1 if unknown

class Stress {
public:
    struct Block { Buf mem; uint32_t seed = 0; std::mutex lock; };
    struct Held { std::vector<std::unique_ptr<Block>> blocks; std::atomic<size_t> next{0}; };   // --fill-memory
    explicit Stress(Dx&);                                // measures the device, then starts the workers
    StressState state() const { return pool_->state(); }
    void stop() { pool_->stop(); }
    struct Load { uint32_t rounds = 16; std::array<std::vector<uint32_t>, 4> hash; std::array<uint64_t, 4> picture{}; };
private:
    void hold(Dx&);
    Load load_; Held held_; std::unique_ptr<StressPool> pool_;       // the pool goes first: its threads use the others
};
}
