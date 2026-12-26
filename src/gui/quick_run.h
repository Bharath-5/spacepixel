// Runs the quick check: every API on every GPU, each in a process of its own, so that a crashing driver ends only its part.
#pragma once
#include "backend/backend.h"
#include <functional>
int runQuick(const Options&, const std::function<bool()>& stop, bool tell, double silence = 150);   // tell: print PROGRESS lines for the GUI; silence: seconds without output that count as a hang
