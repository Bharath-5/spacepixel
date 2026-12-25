// Direct3D 11 load for --stability.
#pragma once
#include "backend/d3d11/dx.h"
#include "harness/stress_pool.h"

namespace dx {
class Stress {
public:
    explicit Stress(Dx&);                                // measures the device, then starts the workers
    StressState state() const { return pool_->state(); }
    void stop() { pool_->stop(); }
    struct Load { uint32_t rounds = 16; std::array<std::vector<uint32_t>, 4> hash; std::array<uint64_t, 4> picture{}; };
private:
    Load load_; std::unique_ptr<StressPool> pool_;       // the pool goes first: its threads read the load
};
}
