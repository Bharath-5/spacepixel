#include "platform.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <thread>
#include <cstdio>
#include <cstdlib>
static std::function<void(const std::string&)> crashFn; static std::atomic<bool> crashed{false};
static void crash(const std::string& what) { if (!crashed.exchange(true)) { std::fprintf(stderr, "CRASH: %s\n", what.c_str()); if (crashFn) crashFn(what); } std::fflush(nullptr); std::_Exit(2); }   // a crash while reporting ends here
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <malloc.h>
#include <new>
void* alignedAlloc(size_t align, size_t size) { return _aligned_malloc(size, align); }
void alignedFree(void* p) { _aligned_free(p); }
double processMemoryMB() { PROCESS_MEMORY_COUNTERS c{}; return K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c) ? c.WorkingSetSize / 1048576. : 0; }
double privateMemoryMB() { PROCESS_MEMORY_COUNTERS_EX c{}; return K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&c, sizeof c) && c.PrivateUsage ? c.PrivateUsage / 1048576. : -1; }
// Counts what this program allocates with new. Drivers and Direct3D are separate modules with their own allocators, so if the
// process grows and this does not, the growth is not in our objects. The minimum hides the jobs' short-lived buffers.
static std::atomic<long long> ownBytes{0}, ownLeast{0};
void* operator new(size_t n) { for (;;) { if (void* p = std::malloc(n ? n : 1)) { ownBytes.fetch_add((long long)_msize(p), std::memory_order_relaxed); return p; } if (auto h = std::get_new_handler()) h(); else throw std::bad_alloc(); } }
void* operator new[](size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept {
    if (!p) return;
    long long n = (long long)_msize(p), now = ownBytes.fetch_sub(n, std::memory_order_relaxed) - n, low = ownLeast.load(std::memory_order_relaxed);
    while (now < low && !ownLeast.compare_exchange_weak(low, now, std::memory_order_relaxed)) {}
    std::free(p);
}
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, size_t) noexcept { ::operator delete(p); }
double ownMemoryMB() { return (double)std::min(ownLeast.exchange(ownBytes.load()), ownBytes.load()) / 1048576; }
static LONG WINAPI crashFilter(EXCEPTION_POINTERS* p) {
    auto& r = *p->ExceptionRecord; HMODULE m = nullptr; char path[MAX_PATH] = "unknown", b[MAX_PATH + 100]; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)r.ExceptionAddress, &m); if (m) GetModuleFileNameA(m, path, sizeof path);
    std::string f = path; f = f.substr(f.find_last_of("\\/") + 1); std::snprintf(b, sizeof b, "%s (code 0x%08lx) in %s+0x%llx", r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? "invalid memory access" : "fatal error", (unsigned long)r.ExceptionCode, f.c_str(), (unsigned long long)((uintptr_t)r.ExceptionAddress - (uintptr_t)m)); crash(b); return EXCEPTION_EXECUTE_HANDLER;
}
void onCrash(std::function<void(const std::string&)> f) { SetUnhandledExceptionFilter(f ? crashFilter : nullptr); crashFn = std::move(f); }
void shortPause() {
    thread_local const struct Timer { HANDLE h = CreateWaitableTimerExA(nullptr, nullptr, 2 /* high resolution, Windows 10 1803 */, TIMER_ALL_ACCESS); ~Timer() { if (h) CloseHandle(h); } } t;
    LARGE_INTEGER d; d.QuadPart = -1000; if (t.h && SetWaitableTimer(t.h, &d, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(t.h, 20); else SwitchToThread();
}
int windowsBuild() {             // GetVersionEx reports an old version to programs without a manifest
    struct { ULONG size, major, minor, build, platform; WCHAR sp[128]; } v{}; v.size = sizeof v; auto nt = GetModuleHandleA("ntdll.dll"); auto fn = nt ? (LONG (WINAPI*)(void*))(void*)GetProcAddress(nt, "RtlGetVersion") : nullptr;
    return fn && fn(&v) == 0 ? (int)v.build : 0;
}
std::string systemName() { auto nt = GetModuleHandleA("ntdll.dll"); return "Windows build " + std::to_string(windowsBuild()) + (nt && GetProcAddress(nt, "wine_get_version") ? " (Wine)" : ""); }
uint64_t cpuClock() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (uint64_t)t.QuadPart; }
std::string programPath() {
    std::wstring w(32768, 0); w.resize(GetModuleFileNameW(nullptr, w.data(), (DWORD)w.size())); std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr); return s;
}
void onInputClosed(std::function<void()> f) { std::thread([f] { char b; DWORD n; while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), &b, 1, &n, nullptr) && n) {} f(); }).detach(); }   // not with stdio, whose locks could block the exit
void leaveOwnConsole() { DWORD ids[2]; if (GetConsoleProcessList(ids, 2) == 1) FreeConsole(); }
#else
#include <csignal>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <execinfo.h>
#include <sys/utsname.h>
#include <unistd.h>
void* alignedAlloc(size_t align, size_t size) { return std::aligned_alloc(align, size); }
void alignedFree(void* p) { std::free(p); }
double privateMemoryMB() { return -1; }
double ownMemoryMB() { return -1; }
double processMemoryMB() {
    long pages = 0; if (std::FILE* f = std::fopen("/proc/self/statm", "r")) { if (std::fscanf(f, "%*s %ld", &pages) != 1) pages = 0; std::fclose(f); }
    return pages * (double)sysconf(_SC_PAGESIZE) / 1048576.;
}
static void crashSignal(int n, siginfo_t* i, void*) {
    Dl_info d{}; char b[500]; void* at = n == SIGSEGV || n == SIGBUS ? i->si_addr : nullptr; void* frames[20]; int k = backtrace(frames, 20); std::string where = "unknown"; for (int j = 2; j < k; j++) if (dladdr(frames[j], &d) && d.dli_fname && !std::strstr(d.dli_fname, "libc.so")) { where = d.dli_fname; where = where.substr(where.rfind('/') + 1); break; }
    std::snprintf(b, sizeof b, "%s at address %p in %s", n == SIGSEGV || n == SIGBUS ? "invalid memory access" : "fatal error", at, where.c_str()); crash(b);
}
void onCrash(std::function<void(const std::string&)> f) {
    for (int n : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT}) {
        struct sigaction a{}, old{}; sigaction(n, nullptr, &old); bool ours = old.sa_flags & SA_SIGINFO && old.sa_sigaction == crashSignal; if (!ours && ((old.sa_flags & SA_SIGINFO) || old.sa_handler != SIG_DFL)) continue;   // leave a sanitizer's handler alone
        if (f) { a.sa_sigaction = crashSignal; a.sa_flags = SA_SIGINFO | SA_NODEFER; } else a.sa_handler = SIG_DFL;
        sigaction(n, &a, nullptr);
    }
    crashFn = std::move(f);
}
void shortPause() { timespec t{0, 50000}; nanosleep(&t, nullptr); }
int windowsBuild() { return 0; }
std::string systemName() { utsname u{}; return uname(&u) == 0 ? std::string(u.sysname) + " " + u.release : "unknown"; }
uint64_t cpuClock() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
std::string programPath() { char b[4096]; ssize_t n = readlink("/proc/self/exe", b, sizeof b); return n > 0 ? std::string(b, (size_t)n) : ""; }
void onInputClosed(std::function<void()> f) { std::thread([f] { char b; ssize_t n; while ((n = read(0, &b, 1)) > 0 || (n < 0 && errno == EINTR)) {} f(); }).detach(); }
void leaveOwnConsole() {}
#endif
