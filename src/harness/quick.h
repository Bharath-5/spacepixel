// Quick check (--quick): what it found on every API and GPU, the verdict, and its reports. gui/quick_run does the running.
#pragma once
#include <cstdio>
#include <string>
#include <vector>

enum class QuickState { Good, Known, Bad, Missing, Stopped };    // Missing: not supported here, which is no fault
struct QuickProblem { std::string id, detail, known, pictures; };   // known: why the driver is expected to fail; pictures: path up to "-actual.png", or empty
struct QuickPart {
    std::string api, device, what;                               // what: "Tests" or "Stress"; empty for an API without a device
    QuickState state = QuickState::Good; std::string text;       // text: the outcome in one line
    std::vector<QuickProblem> problems; std::string folder;      // folder: of the full report, inside the quick check's own
    std::vector<std::string> finished;                           // the tests that need no other try if the driver brought the run down; the one it did that in is last
    bool broken = false;                                         // it did, before all tests had run
};
struct QuickResult { std::vector<QuickPart> parts; bool stopped = false; double seconds = 0; };
QuickState verdict(const QuickResult&);
const char* verdictText(QuickState);
int quickExitCode(QuickState, bool allowKnown);
void printQuick(std::FILE*, const QuickResult&);
void writeQuickHtml(std::FILE*, const QuickResult&);             // in html.cpp

// What a finished process of the check says about the driver.
struct QuickEnd { int code = 0; bool crashed = false, silent = false, stopped = false; std::vector<std::string> lines; };   // silent: ended by us, because nothing came any more
void judge(QuickPart&, const QuickEnd&);                         // reads the results the process left behind; fills in all but api and what
