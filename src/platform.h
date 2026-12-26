// The few things that differ between operating systems. No graphics API and no windowing here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#if defined(__GNUC__) || defined(__clang__)
#define PRINTF_LIKE(f, a) __attribute__((format(printf, f, a)))
#else
#define PRINTF_LIKE(f, a)
#endif
void* alignedAlloc(size_t align, size_t size);   // release with alignedFree
void alignedFree(void*);
double processMemoryMB();        // resident memory, 0 if unknown
double privateMemoryMB();        // Windows: memory reserved for this process alone, resident or not; -1 elsewhere
double ownMemoryMB();            // Windows: least memory held by the program's own C++ objects since the last call; -1 elsewhere
void shortPause();               // about 0.1 ms; an ordinary sleep takes up to 15.6 ms on Windows
// If the program crashes, calls f with what happened and where, then ends with exit code 2. An empty f turns this off again.
void onCrash(std::function<void(const std::string&)> f);
int windowsBuild();              // e.g. 26100; 0 on other systems
std::string systemName();        // name and version of the operating system, without the computer's name
std::string programPath();       // of this program, UTF-8
void onInputClosed(std::function<void()> f);   // calls f from another thread once the standard input ends
void leaveOwnConsole();          // Windows: closes the console window if it was opened only for this program (double-click)
uint64_t cpuClock();             // the clock graphics drivers report as "host time": nanoseconds, or QPC ticks on Windows
