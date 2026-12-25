// Benchmarks for --bench.
#pragma once
#include "backend/vulkan/vk.h"

std::vector<BenchInfo> benchList();
BenchWork makeBench(Vk&, size_t i);
