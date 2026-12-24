#include "platform.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <malloc.h>
void* alignedAlloc(size_t align, size_t size) { return _aligned_malloc(size, align); }
void alignedFree(void* p) { _aligned_free(p); }
double processMemoryMB() { PROCESS_MEMORY_COUNTERS c{}; return K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c) ? c.WorkingSetSize / 1048576. : 0; }
uint64_t cpuClock() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (uint64_t)t.QuadPart; }
#else
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <unistd.h>
void* alignedAlloc(size_t align, size_t size) { return std::aligned_alloc(align, size); }
void alignedFree(void* p) { std::free(p); }
double processMemoryMB() {
    long pages = 0; if (std::FILE* f = std::fopen("/proc/self/statm", "r")) { if (std::fscanf(f, "%*s %ld", &pages) != 1) pages = 0; std::fclose(f); }
    return pages * (double)sysconf(_SC_PAGESIZE) / 1048576.;
}
uint64_t cpuClock() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
#endif
