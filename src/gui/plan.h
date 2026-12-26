// What was chosen in the GUI, and the command line that does it. No windows or graphics here, so tests can check every combination.
#pragma once
#include <string>
#include <vector>

enum class Mode { Quick, Play, Tests, Demo, Stability, Bench, Compare };
struct Plan {
    Mode mode = Mode::Quick;
    std::string api = "vulkan", device, featureLevel;            // device: an index or name, empty for the best one
    int sector = 0; std::string test;                            // a single test wins over a sector
    std::string jobs, benches;                                   // stability: comma-separated kinds of work; benchmark: one id
    double minutes = 5, benchSeconds = 1, tolerance = 10, gpuTimeout = 20; int fillMemory = 0, ticks = 120, seed = 1;
    bool validate = false, headless = false, vsync = false, disrupt = false, allowKnown = false;
    std::string skip, allowFail, shots, record, out, baseline, before, now, injectFail, injectLost, injectHang;

    bool game() const { return mode == Mode::Play || mode == Mode::Tests || mode == Mode::Demo; }
    bool runs() const { return mode != Mode::Compare; }
    // Which settings mean something for the current choice. The GUI greys out the others and args() leaves them out.
    bool canValidate() const { return runs() && mode != Mode::Bench && (api != "opencl" || mode == Mode::Quick); }
    bool canHide() const { return mode == Mode::Quick || mode == Mode::Tests || mode == Mode::Demo || mode == Mode::Stability; }
    bool hasWindow() const { return runs() && mode != Mode::Quick && mode != Mode::Bench && !(canHide() && headless); }
    bool canRecord() const { return mode == Mode::Demo && !(disrupt && hasWindow()); }
    bool canDisrupt() const { return canHide() && hasWindow() && !(mode == Mode::Demo && !record.empty()); }
    bool canFill() const { return mode == Mode::Stability && api != "opencl"; }
    std::string problem() const;                                 // why this cannot be started; empty if it can
    std::vector<std::string> args() const;
};
// What --device should say for one of the lines of --devices. The numbers can change from one process to the next, so its name if that fits no other device.
std::string deviceChoice(const std::vector<std::string>& lines, size_t i);
std::string commandLine(const std::string& program, const std::vector<std::string>& args);   // quoted where needed, to show and copy
