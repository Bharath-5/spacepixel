// Drives a run: sector and test order, game ticks, error recovery and results.
// Knows only the Backend and Host interfaces, so it can be tested without a GPU or a window.
#pragma once
#include "game/game.h"
#include "harness/harness.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

struct Host {                                    // window, input and time
    virtual ~Host() = default;
    struct Events { bool quit = false, resized = false; };
    virtual Events poll() = 0;
    virtual Input input() = 0;
    virtual double now() = 0;                    // seconds
    virtual void disrupt(int) {}                 // --disrupt: the next change of the window, in a fixed order; negative: back to normal
};
constexpr int kDisruptTicks = 20;                // three changes per second
enum ExitCode { kOk = 0, kTestFailed = 1, kError = 2, kIncomplete = 3 };

// Ends the process if the main thread stops making progress. A driver call can block for ever where no
// timeout applies (presenting, compiling), and the results so far must still be reported.
class Watchdog {
public:
    Watchdog(double limit, std::function<void()> onStall);
    ~Watchdog();
    void beat() { beats_++; }
private:
    std::atomic<unsigned> beats_{0}; std::mutex m_; std::condition_variable cv_; bool stop_ = false; std::thread t_;
};
inline constexpr const char* kLeftOut = "left out with --skip";   // why a test named there was skipped
class Runner {
public:
    // freshWindow: the previous backend hung, so its window can no longer be reused.
    using Factory = std::function<std::unique_ptr<Backend>(bool freshWindow)>;
    Runner(const Options&, Factory, Host&);
    int run();                                   // returns an ExitCode; always writes the report
    int list();
    bool hung() const { return hung_; }          // abandoned GPU work may block a normal process exit
    const RunResult& result() const { return res_; }
    const std::string& reportDir() const { return rep_->dir(); }
private:
    // State pattern: each phase has one handler, called once per 60 Hz tick.
    enum class Phase { Next, Warp, Window, Rest, BossWait, Victory };
    void loop();
    [[noreturn]] void giveUp(const std::string& why); [[noreturn]] void stalled();                 // called on the watchdog thread
    void fillTotals();
    void tick();
    void next(); void beginTest(); void endWindow();
    void go(Phase p, int ticks) { phase_ = p; left_ = ticks; shot_ = false; }
    void renderFrame(double dt);
    void screenshot(const std::string& name);
    void finish(Status, const std::string& detail);
    void savePictures();
    bool attempt(const std::function<void()>&);  // runs test code; errors become this test's result
    std::string skipReason(int test, const std::string& id);
    void recover(const std::string& why, bool freshWindow);
    Record& rec() { return res_.rec[(size_t)cur_]; }

    Driver driver_;
    Options opt_; Factory make_; Host& host_; std::unique_ptr<Backend> be_; std::unique_ptr<Report> rep_;
    RunResult res_; std::vector<int> order_; Game game_; DrawList dl_; Hud hud_; FpsWindow fps_;
    Phase phase_ = Phase::Next; int cur_ = -1, sector_ = 0, left_ = 0, recoveries_ = 0, hudFrames_ = 0, recorded_ = 0, ticks_ = 0;
    bool solo_, active_ = false, shot_ = false, bossSpawned_ = false, done_ = false, resync_ = false, hung_ = false;
    double last_ = 0, hudTime_ = 0, start_ = 0; std::atomic<int> exit_{-1};      // exit_: set once the report is written
    std::unique_ptr<Watchdog> dog_;
};
