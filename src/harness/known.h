// Failures that are known faults of a driver, so that a report can tell them from new ones. docs/KNOWN-ISSUES.md describes them in detail.
#pragma once
#include <string>

struct Driver { std::string kind, version; };                    // kind: a short fixed name such as "nvidia"; empty if there is none for it
struct System { int windowsBuild = 0, bits = 64; };              // windowsBuild: 0 on other systems
System thisSystem();
// Why this test is expected to fail, or empty. api is the name used by --api. failed: whether it did; a fault that only occurs sometimes is not
// mentioned if it did not.
std::string knownFault(const std::string& test, const std::string& api, const Driver&, const System& = thisSystem(), bool failed = true);
