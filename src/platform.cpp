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
void shortPause() {
    thread_local const struct Timer { HANDLE h = CreateWaitableTimerExA(nullptr, nullptr, 2 /* high resolution, Windows 10 1803 */, TIMER_ALL_ACCESS); ~Timer() { if (h) CloseHandle(h); } } t;
    LARGE_INTEGER d; d.QuadPart = -1000; if (t.h && SetWaitableTimer(t.h, &d, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(t.h, 20); else SwitchToThread();
}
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
void shortPause() { timespec t{0, 50000}; nanosleep(&t, nullptr); }
uint64_t cpuClock() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
#endif
