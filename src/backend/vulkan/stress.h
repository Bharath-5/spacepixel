// GPU load for --stability. Worker threads use one device at the same time and check every result.
#pragma once
#include "backend/vulkan/vk.h"
#include <atomic>
#include <mutex>

class Stress {
public:
    explicit Stress(Vk&);                                // measures the GPU, then starts the workers
    ~Stress() { stop(); }
    StressState state() const;                           // throws DeviceLost / DeviceHung if a worker hit one
    void stop();
    struct Load { uint32_t rounds = 16, cubes = 64; std::array<std::vector<uint32_t>, 4> hash; std::array<uint64_t, 4> picture{}; };
private:
    void worker(unsigned index);
    struct Count { std::atomic<uint64_t> runs{0}, failures{0}; std::string error; };
    Vk& vk_; Load load_; std::vector<Count> counts_; std::vector<std::thread> threads_; std::atomic<bool> stop_{false};
    mutable std::mutex m_; std::string fatal_; bool hung_ = false;
};
