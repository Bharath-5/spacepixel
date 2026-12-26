// API-neutral contract between the game/harness and a graphics backend.
#pragma once
#include "backend/evidence.h"
#include "game/drawlist.h"
#include "harness/known.h"
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

struct Options {
    bool demo = false, headless = false, validate = false, list = false, nogame = false, vsync = false;
    bool quick = false, apiGiven = false;        // --quick: every API on every GPU, or only the --api given
    bool disrupt = false, allowKnown = false;    // --disrupt: change the window all the time, and replace the device between sectors
    bool bench = false;                          // --bench
    bool devices = false, stopOnEof = false;     // --devices; --stop-on-eof: end the run when the standard input closes, for the GUI
    int fillMemory = 0;                          // --fill-memory: percent of the free GPU memory
    double benchSeconds = 1, tolerance = .1;     // measuring time per benchmark; how much slower than the baseline is a regression
    bool cpuFallback = false;                                    // set by a backend that only draws: without a GPU, a CPU driver will do
    int sector = 0, ticks = 120;
    double stability = 0;                        // minutes; 0 = normal run
    double gpuTimeout = 20, stallLimit = 0;      // stallLimit: seconds without progress before the watchdog ends the run; 0 = automatic
    uint64_t seed = 1;
    std::string api = "vulkan", featureLevel, device, test, injectFail, injectLost, injectHang, allowFail, skip, shots, record, baseline, out = "results";
};
struct TestInfo { std::string id, name; int sector = 0; };
struct Coverage { std::vector<std::string> covered, uncoveredFeatures, uncoveredExts, promotedExts, untestable; };

// The device is unusable; the caller must destroy the backend and create a new one.
struct DeviceLost : std::runtime_error { using runtime_error::runtime_error; };
// The GPU never finished. The backend abandons its objects, since waiting for them could block forever.
struct DeviceHung : DeviceLost { using DeviceLost::DeviceLost; };
// No device fits --device. devices: one line each, starting with the index.
struct NoDevice : std::runtime_error { std::vector<std::string> devices; NoDevice(const std::string& m, std::vector<std::string> d) : runtime_error(m), devices(std::move(d)) {} };
// This computer or device cannot run this API at all, which is no fault of a driver.
struct Unsupported : std::runtime_error { explicit Unsupported(const std::string& m) : runtime_error("not supported: " + m) {} };
inline constexpr const char* kSoftware = " [software]";           // ends the name of a device that is no GPU in the list of devices
// Thrown by beginTest when support is only discovered during setup; reported as SKIPPED.
struct SkipTest : std::runtime_error { using runtime_error::runtime_error; };

// --stability: what the backend's stress threads have done so far.
struct StressStat { std::string id, name; uint64_t runs = 0, failures = 0; std::string error; };
struct StressState { int threads = 0; std::vector<StressStat> jobs; };

// --bench: one kind of work. run(n) does it n times, waits for the GPU and returns the seconds that took.
struct BenchInfo { std::string id, name, unit; };
struct BenchWork { std::function<double(uint32_t n)> run; double amount = 1; std::function<void()> check; };   // amount: units per round; check: throws if the last run's output is wrong

struct Backend {
    virtual ~Backend() = default;
    virtual std::string deviceName() const = 0;
    virtual std::string deviceTag() const = 0;   // short, filesystem-safe
    virtual std::string apiName() const = 0;
    virtual Driver driver() const { return {}; }  // which driver this is, to look up its known faults
    virtual bool uncapped() const = 0;           // presentation not limited by vsync
    virtual const std::vector<TestInfo>& tests() const = 0;
    virtual std::string skipReason(int i) = 0;   // empty when the test can run
    virtual void beginTest(int i) = 0;           // setup and first verification; throws on failure
    virtual void endTest() = 0;                  // final verification and teardown; throws on failure
    virtual void abortTest() = 0;                // teardown without verification
    virtual Pictures evidence() { return {}; }   // after a failure and before abortTest: what the test saw. Must not use the device
    virtual double render(const DrawList&) = 0;  // returns GPU ms of a recent frame, or <0
    virtual void resized() = 0;
    virtual void screenshot(const std::string& path) = 0;
    virtual Coverage coverage() = 0;
    // Optional: benchmarks. bench() may throw SkipTest.
    virtual std::vector<BenchInfo> benches() const { return {}; }
    virtual BenchWork bench(size_t) { throw std::logic_error("no such benchmark"); }
    // Optional: load the GPU from several threads while render() keeps being called.
    virtual void stressStart() { throw std::runtime_error("this graphics API has no stability mode yet"); }
    virtual StressState stress() const { return {}; }   // throws DeviceLost / DeviceHung if a stress thread hit one
    virtual double gpuMemoryMB() { return -1; }  // used by this process; <0 if unknown
    virtual void stressStop() {}                 // waits for the threads; stress() stays readable
};

// Draws the game for APIs that cannot draw themselves, such as OpenCL.
struct Renderer {
    virtual ~Renderer() = default;
    virtual bool uncapped() const = 0;
    virtual double render(const DrawList&) = 0;
    virtual void resized() = 0;
    virtual void screenshot(const std::string& path) = 0;
    virtual void show(const uint32_t* rgba) = 0;  // 64x64 pixels for the target core; null for a blank one
};

// Factory: maps an API name (--api) to a constructor. New APIs register here and nothing else changes.
class BackendRegistry {
public:
    using Create = std::function<std::unique_ptr<Backend>(const Options&, void* window)>;
    void add(const std::string& name, Create c) { makers_[name] = std::move(c); }
    std::unique_ptr<Backend> create(const Options& o, void* window) const {
        auto i = makers_.find(o.api);
        if (i == makers_.end()) { std::string s; for (auto& m : makers_) s += " " + m.first; throw std::runtime_error("unknown --api " + o.api + "; available:" + s); }
        return i->second(o, window);
    }
private:
    std::map<std::string, Create> makers_;
};
