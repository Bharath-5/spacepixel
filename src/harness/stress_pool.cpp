#include "harness/stress_pool.h"
#include <algorithm>

StressPool::StressPool(std::vector<JobInfo> jobs, Make make, const std::string& only) : jobs_(std::move(jobs)), make_(std::move(make)), counts_(jobs_.size()) {
    std::string ids; for (size_t i = 0; i < jobs_.size(); i++) { ids += " " + jobs_[i].id; if (only.empty() || jobs_[i].id == only) use_.push_back(i); }
    if (use_.empty()) throw std::runtime_error("no stress job called " + only + "; available:" + ids);
    unsigned n = std::clamp(std::thread::hardware_concurrency(), 4u, 8u);
    try { for (unsigned i = 0; i < n; i++) threads_.emplace_back([this, i] { work(i); }); } catch (...) { stop(); throw; }
}
void StressPool::stop() { stop_ = true; for (auto& t : threads_) if (t.joinable()) t.join(); }
void StressPool::work(unsigned w) {
    auto die = [&](const std::exception& x, bool hung) { std::lock_guard g(m_); if (fatal_.empty()) { fatal_ = x.what(); hung_ = hung; } stop_ = true; };
    try {
        auto worker = make_(w);
        for (uint32_t n = w; !stop_; n++) {              // each thread starts at a different job, so all kinds overlap
            size_t k = use_[n % use_.size()]; auto& c = counts_[k];
            try { worker->run(k, n); c.runs++; }
            catch (DeviceLost&) { throw; }
            catch (std::exception& x) { std::lock_guard g(m_); if (!c.failures++) c.error = x.what(); }
        }
    } catch (DeviceHung& x) { die(x, true); } catch (std::exception& x) { die(x, false); }
}
StressState StressPool::state() const {
    std::lock_guard g(m_); if (!fatal_.empty()) { if (hung_) throw DeviceHung(fatal_); throw DeviceLost(fatal_); }
    StressState s; s.threads = (int)threads_.size(); for (size_t i : use_) s.jobs.push_back({jobs_[i].id, jobs_[i].name, counts_[i].runs, counts_[i].failures, counts_[i].error}); return s;
}
