// Worker threads for --stability. Each graphics API supplies the jobs; this runs them, counts results and stops cleanly.
#pragma once
#include "backend/backend.h"
#include <atomic>
#include <mutex>
#include <thread>

class StressPool {
public:
    struct JobInfo { std::string id, name; };
    // One per thread, created and destroyed on that thread. run() throws on a wrong result, DeviceLost or DeviceHung if the device is gone.
    struct Worker { virtual ~Worker() = default; virtual void run(size_t job, uint32_t n) = 0; };
    using Make = std::function<std::unique_ptr<Worker>(unsigned index)>;
    StressPool(std::vector<JobInfo> jobs, Make make, const std::string& only = "");   // only: ids of the jobs to run, separated by commas
       // starts 4 to 8 threads, depending on the CPU
    ~StressPool() { stop(); }
    StressState state() const;                           // throws DeviceLost / DeviceHung if a worker hit one
    void stop();
private:
    void work(unsigned index);
    struct Count { std::atomic<uint64_t> runs{0}, failures{0}; std::string error; };
    std::vector<JobInfo> jobs_; std::vector<size_t> use_; Make make_; std::vector<Count> counts_; std::vector<std::thread> threads_; std::atomic<bool> stop_{false};
    mutable std::mutex m_; std::string fatal_; bool hung_ = false;
};
