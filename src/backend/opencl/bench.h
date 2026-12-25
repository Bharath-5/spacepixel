// Benchmarks for --bench.
#pragma once
#include "backend/opencl/cl.h"

namespace ocl {
std::vector<BenchInfo> benchList();
BenchWork makeBench(Cl&, size_t i);
}
