// The few things that differ between operating systems. No graphics API and no windowing here.
#pragma once
#include <cstddef>
#include <cstdint>
#if defined(__GNUC__) || defined(__clang__)
#define PRINTF_LIKE(f, a) __attribute__((format(printf, f, a)))
#else
#define PRINTF_LIKE(f, a)
#endif
void* alignedAlloc(size_t align, size_t size);   // release with alignedFree
void alignedFree(void*);
double processMemoryMB();        // resident memory, 0 if unknown
void shortPause();               // about 0.1 ms; an ordinary sleep takes up to 15.6 ms on Windows
uint64_t cpuClock();             // the clock graphics drivers report as "host time": nanoseconds, or QPC ticks on Windows
