// The command line: every option, and which of them work together. Shared by main and the GUI.
#pragma once
#include "backend/backend.h"
#include <string>
#include <vector>
void usage();
bool parseOptions(const std::vector<std::string>& args, Options&);   // false after --help; throws on bad or contradictory options
