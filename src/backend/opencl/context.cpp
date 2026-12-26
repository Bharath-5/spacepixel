// Loading OpenCL, choosing a device, and answering what it supports.
#include "backend/opencl/cl.h"
#include <SDL3/SDL_loadso.h>
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <sstream>

namespace ocl {
std::string strf(const char* f, ...) { va_list a; va_start(a, f); char b[2048]; std::vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
static const char* errName(cl_int r) {
    switch (r) {
#define E(x) case x: return #x;
        E(CL_DEVICE_NOT_AVAILABLE) E(CL_COMPILER_NOT_AVAILABLE) E(CL_MEM_OBJECT_ALLOCATION_FAILURE) E(CL_OUT_OF_RESOURCES) E(CL_OUT_OF_HOST_MEMORY) E(CL_IMAGE_FORMAT_MISMATCH) E(CL_IMAGE_FORMAT_NOT_SUPPORTED)
        E(CL_BUILD_PROGRAM_FAILURE) E(CL_COMPILE_PROGRAM_FAILURE) E(CL_LINK_PROGRAM_FAILURE) E(CL_EXEC_STATUS_ERROR_FOR_EVENTS_IN_WAIT_LIST) E(CL_MISALIGNED_SUB_BUFFER_OFFSET) E(CL_INVALID_VALUE) E(CL_INVALID_CONTEXT)
        E(CL_INVALID_QUEUE_PROPERTIES) E(CL_INVALID_COMMAND_QUEUE) E(CL_INVALID_HOST_PTR) E(CL_INVALID_MEM_OBJECT) E(CL_INVALID_IMAGE_FORMAT_DESCRIPTOR) E(CL_INVALID_IMAGE_SIZE) E(CL_INVALID_SAMPLER) E(CL_INVALID_BINARY)
        E(CL_INVALID_BUILD_OPTIONS) E(CL_INVALID_PROGRAM) E(CL_INVALID_PROGRAM_EXECUTABLE) E(CL_INVALID_KERNEL_NAME) E(CL_INVALID_KERNEL) E(CL_INVALID_ARG_INDEX) E(CL_INVALID_ARG_VALUE) E(CL_INVALID_ARG_SIZE)
        E(CL_INVALID_KERNEL_ARGS) E(CL_INVALID_WORK_DIMENSION) E(CL_INVALID_WORK_GROUP_SIZE) E(CL_INVALID_WORK_ITEM_SIZE) E(CL_INVALID_GLOBAL_OFFSET) E(CL_INVALID_EVENT_WAIT_LIST) E(CL_INVALID_EVENT) E(CL_INVALID_OPERATION)
        E(CL_INVALID_BUFFER_SIZE) E(CL_INVALID_PROPERTY) E(CL_INVALID_IMAGE_DESCRIPTOR) E(CL_INVALID_DEVICE_PARTITION_COUNT)
#undef E
        default: return "OpenCL error";
    }
}
void clCheck(cl_int r, const char* what) {
    if (r == CL_SUCCESS) return;
    std::string w = what; if (w.size() > 60) w = w.substr(0, w.find('(')); auto m = strf("%s: %s (%d)", w.c_str(), errName(r), r);
    if (r == CL_DEVICE_NOT_AVAILABLE) throw DeviceLost(m);
    throw ClError(m);
}
static void load() {
    static SDL_SharedObject* lib = nullptr; if (lib) return;     // kept for the whole run: drivers do not expect to be unloaded
#if defined(_WIN32)
    const char* names[] = {"OpenCL.dll"};
#elif defined(__APPLE__)
    const char* names[] = {"/System/Library/Frameworks/OpenCL.framework/OpenCL"};
#else
    const char* names[] = {"libOpenCL.so.1", "libOpenCL.so"};
#endif
    for (auto n : names) if (!lib) lib = SDL_LoadObject(n);
    if (!lib) throw Unsupported("OpenCL is not installed: no OpenCL library was found. Install the OpenCL driver for your GPU, or PoCL to use the CPU");
#define X(f) api::f = (f##_fn)SDL_LoadFunction(lib, #f);
    OCL_FUNCTIONS(X)
#undef X
#define X(f) if (!f) throw Unsupported("the OpenCL library is older than version 1.2: it has no " #f);
    OCL_FUNCTIONS_12(X)
#undef X
}
static int libraryVersion() {
#define X(f) && f
    return !(true OCL_FUNCTIONS_20(X)) ? 120 : !(true OCL_FUNCTIONS_21(X)) ? 200 : !(true OCL_FUNCTIONS_22(X)) ? 210 : !(true OCL_FUNCTIONS_30(X)) ? 220 : 300;
#undef X
}
static std::string platText(cl_platform_id p, cl_platform_info i) { size_t n = 0; if (clGetPlatformInfo(p, i, 0, nullptr, &n) != CL_SUCCESS || !n) return ""; std::string s(n, 0); clGetPlatformInfo(p, i, n, s.data(), nullptr); s.resize(std::strlen(s.c_str())); return s; }
static std::string devText(cl_device_id d, cl_device_info i) { size_t n = 0; if (clGetDeviceInfo(d, i, 0, nullptr, &n) != CL_SUCCESS || !n) return ""; std::string s(n, 0); clGetDeviceInfo(d, i, n, s.data(), nullptr); s.resize(std::strlen(s.c_str())); return s; }
static std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
std::string Cl::text(cl_device_info i) const { return devText(dev, i); }

Cl::Cl(const Options& o) : opt(o) {
    if (o.validate) throw std::runtime_error("--validate needs the Vulkan validation layers and has no OpenCL equivalent; leave it out with --api opencl");
    load();
    struct Found { cl_platform_id p; cl_device_id d; cl_device_type t; std::string name, plat; int rank; }; std::vector<Found> all;
    cl_uint np = 0; clGetPlatformIDs(0, nullptr, &np); std::vector<cl_platform_id> ps(np); if (np) CL(clGetPlatformIDs(np, ps.data(), nullptr));
    for (auto p : ps) {
        cl_uint n = 0; if (clGetDeviceIDs(p, CL_DEVICE_TYPE_ALL, 0, nullptr, &n) != CL_SUCCESS || !n) continue; std::vector<cl_device_id> ds(n); CL(clGetDeviceIDs(p, CL_DEVICE_TYPE_ALL, n, ds.data(), nullptr));
        for (auto d : ds) { cl_device_type t = 0; clGetDeviceInfo(d, CL_DEVICE_TYPE, sizeof t, &t, nullptr); all.push_back({p, d, t, devText(d, CL_DEVICE_NAME), platText(p, CL_PLATFORM_NAME), t & CL_DEVICE_TYPE_GPU ? 0 : t & CL_DEVICE_TYPE_ACCELERATOR ? 1 : 2}); }
    }
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.rank < b.rank; });
    const char* hint = "With Mesa drivers, set the environment variable RUSTICL_ENABLE to iris (Intel), radeonsi (AMD) or nouveau (NVIDIA)";
    if (all.empty()) throw Unsupported(std::string("no OpenCL device found. Install the OpenCL driver for your GPU, or PoCL to use the CPU. ") + hint);
    const Found* pick = o.device.empty() ? &all[0] : nullptr; auto want = lower(o.device);
    if (!pick && want.find_first_not_of("0123456789") == std::string::npos) { size_t i = want.size() < 4 ? std::stoul(want) : ~size_t(0); if (i < all.size()) pick = &all[i]; }
    for (auto& f : all) if (!pick && (want == "cpu" ? f.rank == 2 : want == "gpu" ? f.rank == 0 : (lower(f.name + " " + f.plat).find(want) != std::string::npos || lower(f.name + " (" + f.plat + ")").find(want) != std::string::npos))) pick = &f;
    if (!pick || o.devices) { std::string s; std::vector<std::string> list; for (size_t i = 0; i < all.size(); i++) { list.push_back(strf("%zu: %s (%s)%s", i, all[i].name.c_str(), all[i].plat.c_str(), all[i].rank == 2 ? kSoftware : "")); s += "\n  " + list.back(); } throw NoDevice("no OpenCL device matches '" + o.device + "'; available:" + s + "\n" + hint, list); }
    if (o.device.empty() && pick->rank == 2) std::fprintf(stderr, "NOTE: no OpenCL GPU found, using the CPU. %s\n", hint);
    plat = pick->p; dev = pick->d; type = pick->t; name = pick->name; platName = pick->plat; driver = text(CL_DRIVER_VERSION);
    int a = 1, b = 0; std::sscanf(text(CL_DEVICE_VERSION).c_str(), "OpenCL %d.%d", &a, &b); deviceVersion = version = a * 100 + b * 10;
    if (version < 120) throw Unsupported("OpenCL 1.2 or newer is needed; this device has " + text(CL_DEVICE_VERSION));
    if (int v = libraryVersion(); v < std::min(version, 300)) { version = v; std::fprintf(stderr, "NOTE: the OpenCL library only offers version %d.%d, so tests of newer functions are skipped. Update your OpenCL loader\n", v / 100, v / 10 % 10); }
    images = info<cl_bool>(CL_DEVICE_IMAGE_SUPPORT); std::istringstream es(text(CL_DEVICE_EXTENSIONS)); for (std::string e; es >> e;) exts.insert(e);
    if (deviceVersion >= 300) { size_t n = 0; if (clGetDeviceInfo(dev, CL_DEVICE_OPENCL_C_FEATURES, 0, nullptr, &n) == CL_SUCCESS && n) { std::vector<cl_name_version> v(n / sizeof(cl_name_version)); clGetDeviceInfo(dev, CL_DEVICE_OPENCL_C_FEATURES, n, v.data(), nullptr); for (auto& x : v) macros.insert(x.name); } }
    cl_context_properties cp[] = {CL_CONTEXT_PLATFORM, (cl_context_properties)plat, 0}; ctx = mk([&](cl_int* r) { return clCreateContext(cp, 1, &dev, nullptr, nullptr, r); });
}
Cl::~Cl() { if (ctx && !*hung) clReleaseContext(ctx); }

std::string Cl::missing(const std::string& n) const {
    auto need = [&](bool ok, const std::string& what) { return ok ? std::string() : (version < deviceVersion ? "device or OpenCL library lacks " : "device lacks ") + what; };
    if (n.rfind("cl:", 0) == 0) { int v = (n[3] - '0') * 100 + (n[5] - '0') * 10; return need(version >= v, "OpenCL " + n.substr(3)); }
    if (n.rfind("cl_", 0) == 0) return need(exts.count(n) > 0, "extension " + n);
    // OpenCL 2.x devices have no feature macros; there these features are mandatory.
    if (n.rfind("__opencl_c_", 0) == 0) return need(macros.count(n) > 0 || (deviceVersion >= 200 && deviceVersion < 300 && n.find("_ext_") == std::string::npos && n.find("dot_product") == std::string::npos), "feature " + n);
    if (n == "images") return need(images, "image support");
    if (n == "native") return need(info<cl_device_exec_capabilities>(CL_DEVICE_EXECUTION_CAPABILITIES) & CL_EXEC_NATIVE_KERNEL, "native kernels");
    if (n == "out-of-order") return need(info<cl_command_queue_properties>(CL_DEVICE_QUEUE_ON_HOST_PROPERTIES) & CL_QUEUE_OUT_OF_ORDER_EXEC_MODE_ENABLE, "out-of-order queues");
    if (n == "svm-coarse") return need(version >= 200 && info<cl_device_svm_capabilities>(CL_DEVICE_SVM_CAPABILITIES) & CL_DEVICE_SVM_COARSE_GRAIN_BUFFER, "shared virtual memory");
    if (n == "svm-fine") return need(version >= 200 && info<cl_device_svm_capabilities>(CL_DEVICE_SVM_CAPABILITIES) & CL_DEVICE_SVM_FINE_GRAIN_BUFFER, "fine-grained shared virtual memory");
    if (n == "svm-system") return need(version >= 200 && info<cl_device_svm_capabilities>(CL_DEVICE_SVM_CAPABILITIES) & CL_DEVICE_SVM_FINE_GRAIN_SYSTEM, "shared virtual memory with ordinary pointers");
    if (n == "spirv") return need(version >= 210 && text(CL_DEVICE_IL_VERSION).find("SPIR-V") != std::string::npos, "SPIR-V kernels");
    if (n == "partition") { size_t s = 0; cl_device_partition_property p[8] = {}; clGetDeviceInfo(dev, CL_DEVICE_PARTITION_PROPERTIES, sizeof p, p, &s); return need(std::count(p, p + 8, CL_DEVICE_PARTITION_EQUALLY) > 0 && info<cl_uint>(CL_DEVICE_MAX_COMPUTE_UNITS) > 1, "sub-devices"); }
    if (n == "pipes") return need(version >= 200 && (deviceVersion < 300 || info<cl_bool>(CL_DEVICE_PIPE_SUPPORT)), "pipes");
    if (n == "device-queue") return need(version >= 200 && (deviceVersion < 300 || info<cl_device_device_enqueue_capabilities>(CL_DEVICE_DEVICE_ENQUEUE_CAPABILITIES) & CL_DEVICE_QUEUE_SUPPORTED), "device-side queues");
    if (n == "non-uniform") return need(version >= 200 && (deviceVersion < 300 || info<cl_bool>(CL_DEVICE_NON_UNIFORM_WORK_GROUP_SUPPORT)), "non-uniform work-groups");
    if (n == "group-functions") return need(version >= 200 && (deviceVersion < 300 || info<cl_bool>(CL_DEVICE_WORK_GROUP_COLLECTIVE_FUNCTIONS_SUPPORT)), "work-group collective functions");
    if (n == "globals") return need(version >= 200 && info<size_t>(CL_DEVICE_MAX_GLOBAL_VARIABLE_SIZE) >= 256, "program-scope variables");
    if (n == "subgroups") return need(version >= 210 && (deviceVersion < 300 || info<cl_uint>(CL_DEVICE_MAX_NUM_SUB_GROUPS) > 0), "subgroups");
    if (n == "timer") { cl_ulong t = 0; return need(version >= 210 && clGetPlatformInfo(plat, CL_PLATFORM_HOST_TIMER_RESOLUTION, sizeof t, &t, nullptr) == CL_SUCCESS && t, "synchronized timers"); }
    throw std::logic_error("unknown requirement " + n);
}
bool Cl::alive() const {
    if (simulateLost) return false;
    struct Probe { cl_command_queue q{}; cl_mem m{}; cl_event e{}; ~Probe() { if (e) clReleaseEvent(e); if (m) clReleaseMemObject(m); if (q) clReleaseCommandQueue(q); } }; auto p = std::make_unique<Probe>(); cl_uint got = 0, want = 0x5AFE;
    try {
        p->q = mk([&](cl_int* r) { return version >= 200 ? clCreateCommandQueueWithProperties(ctx, dev, nullptr, r) : clCreateCommandQueue(ctx, dev, 0, r); }); p->m = mk([&](cl_int* r) { return clCreateBuffer(ctx, CL_MEM_READ_WRITE, 4, nullptr, r); });
        CL(clEnqueueFillBuffer(p->q, p->m, &want, 4, 0, 4, 0, nullptr, nullptr)); CL(clEnqueueMarkerWithWaitList(p->q, 0, nullptr, &p->e)); CL(clFlush(p->q)); wait(p->e); CL(clEnqueueReadBuffer(p->q, p->m, CL_TRUE, 0, 4, &got, 0, nullptr, nullptr)); return got == want;
    } catch (DeviceHung&) { (void)p.release(); throw; } catch (std::exception&) { return false; }
}
void Cl::wait(cl_event e) const {
    auto t0 = std::chrono::steady_clock::now();
    for (int spin = 0;; spin++) {
        cl_int s = CL_QUEUED; CL(clGetEventInfo(e, CL_EVENT_COMMAND_EXECUTION_STATUS, sizeof s, &s, nullptr)); if (s == CL_COMPLETE) return; if (s < 0) clCheck(s, "a queued command failed");
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > opt.gpuTimeout) { *hung = true; throw DeviceHung(strf("GPU did not finish within %.0f s", opt.gpuTimeout)); }
        if (spin < 200) std::this_thread::yield(); else shortPause();
    }
}
}
