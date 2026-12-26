// Remembers the pictures a test read back and which of their pixels it checked, so that a failure can be shown and not only described.
// Tests need no code for this: near/close, eq and grid find a value's pixel by its place in memory.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

inline uint32_t colour(const std::array<int, 4>& c) { uint32_t v = 0; for (int k = 0; k < 4; k++) v |= (uint32_t)(c[(size_t)k] < 0 ? 0 : c[(size_t)k] > 255 ? 255 : c[(size_t)k]) << 8 * k; return v; }
struct Pictures {
    enum State : uint8_t { Unchecked, Right, Wrong };
    uint32_t w = 0, h = 0; bool colours = false;                 // otherwise the 32-bit values are data
    std::vector<uint32_t> actual, expected; std::vector<uint8_t> state;   // expected: only valid where something was checked
    bool empty() const { return actual.empty(); }
};
class Witness {
    struct Seen { uintptr_t at; Pictures p; };
    std::deque<Seen> seen_; bool on_ = false, failed_ = false;
    static constexpr size_t kKeep = 4, kMost = 1 << 18;
public:
    void start() { on_ = true; }                                 // off for stress jobs and benchmarks, which would only be slowed down
    // v: what the test is about to receive. Its memory must stay where it is, as it does when a vector is returned.
    void saw(const void* v, size_t elem, size_t w, size_t h) {
        if (!on_ || failed_) return;                              // what comes later cannot explain the first failure
        auto at = (uintptr_t)v; for (auto i = seen_.begin(); i != seen_.end();) i = i->at == at ? seen_.erase(i) : i + 1;   // that memory was freed and used again
        if (elem != 4 || !w || !h || w * h > kMost) return;
        Seen s; s.at = at; s.p.w = (uint32_t)w; s.p.h = (uint32_t)h; s.p.actual.resize(w * h); std::memcpy(s.p.actual.data(), v, w * h * 4); s.p.expected.resize(w * h); s.p.state.resize(w * h);
        seen_.push_back(std::move(s)); if (seen_.size() > kKeep) seen_.pop_front();
    }
    void sawData(const void* v, size_t elem, size_t n) { size_t w = n < 64 ? n : 64; if (w && n % w == 0) saw(v, elem, w, n / w); else saw(v, 0, 0, 0); }
    void checked(const uint32_t& got, uint32_t want, bool ok, bool colours) {
        auto a = (uintptr_t)&got;
        for (auto i = seen_.rbegin(); i != seen_.rend(); ++i) {
            auto& p = i->p; size_t k = (a - i->at) / 4; if (a < i->at || k >= p.actual.size() || p.actual[k] != got) continue;
            p.expected[k] = want; if (p.state[k] != Pictures::Wrong) p.state[k] = ok ? Pictures::Right : Pictures::Wrong;
            p.colours |= colours; return;
        }
    }
    void failed() { failed_ = true; }
    // The picture with a wrong pixel, or else the last one read. A few loose numbers are no picture.
    Pictures take() {
        if (!failed_) return {};
        for (auto& s : seen_) for (auto x : s.p.state) if (x == Pictures::Wrong) return s.p;
        for (auto i = seen_.rbegin(); i != seen_.rend(); ++i) if (i->p.w >= 16 && i->p.h >= 16) return i->p;
        return {};
    }
};
