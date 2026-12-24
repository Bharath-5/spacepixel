// OpenCL load for --stability.
#pragma once
#include "backend/opencl/cl.h"
#include "harness/stress_pool.h"

namespace ocl {
class Stress {
public:
    explicit Stress(Cl&);                                // measures the device, then starts the workers
    StressState state() const { return pool_->state(); }
    void stop() { pool_->stop(); }
    struct Load { uint32_t rounds = 16; std::array<std::vector<uint32_t>, 4> hash; };
private:
    Load load_; std::unique_ptr<StressPool> pool_;       // the pool goes first: its threads read the load
};
}
