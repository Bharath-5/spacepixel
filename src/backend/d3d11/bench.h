// Benchmarks for --bench.
#pragma once
#include "backend/d3d11/dx.h"

namespace dx {
std::vector<BenchInfo> benchList();
BenchWork makeBench(Dx&, size_t i);
}
