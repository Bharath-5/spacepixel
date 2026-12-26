// OpenCL backend internals: run-time loader, device, and Env, the toolbox a test works with.
#pragma once
#define CL_TARGET_OPENCL_VERSION 300
#define CL_USE_DEPRECATED_OPENCL_1_2_APIS   // the only way to create queues and samplers on 1.2 devices
#define CL_ENABLE_BETA_EXTENSIONS             // command buffers are still marked provisional
#define CL_NO_PROTOTYPES
#define CL_NO_EXTENSION_PROTOTYPES
#include <CL/cl.h>
#include <CL/cl_function_types.h>
#include <CL/cl_ext.h>
#include "backend/backend.h"
#include "platform.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <set>
#include <string_view>
#include <thread>
#include <utility>

namespace ocl {
std::string strf(const char* fmt, ...) PRINTF_LIKE(1, 2);

// Every core function the program uses. Loaded at run time, so machines without OpenCL can still run the Vulkan tests.
// Grouped by the version that introduced them: Cl::version never exceeds what the loaded library offers.
#define OCL_FUNCTIONS_12(X) X(clGetPlatformIDs) X(clGetPlatformInfo) X(clGetDeviceIDs) X(clGetDeviceInfo) X(clCreateSubDevices) X(clReleaseDevice) X(clCreateContext) \
    X(clReleaseContext) X(clCreateCommandQueue) X(clReleaseCommandQueue) X(clCreateBuffer) X(clCreateSubBuffer) X(clCreateImage) X(clReleaseMemObject) \
    X(clGetSupportedImageFormats) X(clGetMemObjectInfo) X(clGetImageInfo) X(clSetMemObjectDestructorCallback) X(clCreateSampler) X(clReleaseSampler) \
    X(clCreateProgramWithSource) X(clCreateProgramWithBinary) X(clCreateProgramWithBuiltInKernels) X(clReleaseProgram) X(clBuildProgram) X(clCompileProgram) \
    X(clLinkProgram) X(clGetProgramInfo) X(clGetProgramBuildInfo) X(clCreateKernel) X(clCreateKernelsInProgram) X(clReleaseKernel) X(clSetKernelArg) X(clGetKernelInfo) \
    X(clGetKernelArgInfo) X(clGetKernelWorkGroupInfo) X(clWaitForEvents) X(clGetEventInfo) X(clCreateUserEvent) X(clSetUserEventStatus) X(clReleaseEvent) \
    X(clSetEventCallback) X(clGetEventProfilingInfo) X(clFlush) X(clFinish) X(clEnqueueReadBuffer) X(clEnqueueReadBufferRect) X(clEnqueueWriteBuffer) \
    X(clEnqueueWriteBufferRect) X(clEnqueueFillBuffer) X(clEnqueueCopyBuffer) X(clEnqueueCopyBufferRect) X(clEnqueueReadImage) X(clEnqueueWriteImage) \
    X(clEnqueueFillImage) X(clEnqueueCopyImage) X(clEnqueueCopyImageToBuffer) X(clEnqueueCopyBufferToImage) X(clEnqueueMapBuffer) X(clEnqueueMapImage) \
    X(clEnqueueUnmapMemObject) X(clEnqueueMigrateMemObjects) X(clEnqueueNDRangeKernel) X(clEnqueueNativeKernel) X(clEnqueueMarkerWithWaitList) \
    X(clEnqueueBarrierWithWaitList) X(clGetExtensionFunctionAddressForPlatform) X(clRetainMemObject) X(clRetainCommandQueue) \
    X(clRetainSampler) X(clRetainKernel) X(clRetainProgram) X(clRetainEvent) X(clRetainContext) X(clGetCommandQueueInfo) X(clGetSamplerInfo) X(clGetContextInfo)
#define OCL_FUNCTIONS_20(X) X(clCreateCommandQueueWithProperties) X(clCreatePipe) X(clSVMAlloc) X(clSVMFree) X(clEnqueueSVMMap) X(clEnqueueSVMUnmap) X(clEnqueueSVMMemcpy) \
    X(clEnqueueSVMMemFill) X(clSetKernelArgSVMPointer) X(clSetKernelExecInfo) X(clEnqueueSVMFree) X(clCreateSamplerWithProperties)
#define OCL_FUNCTIONS_21(X) X(clCreateProgramWithIL) X(clCloneKernel) X(clGetKernelSubGroupInfo) X(clGetDeviceAndHostTimer) X(clGetHostTimer) X(clEnqueueSVMMigrateMem)
#define OCL_FUNCTIONS_22(X) X(clSetProgramSpecializationConstant)
#define OCL_FUNCTIONS_30(X) X(clCreateBufferWithProperties) X(clCreateImageWithProperties) X(clSetContextDestructorCallback)
#define OCL_FUNCTIONS(X) OCL_FUNCTIONS_12(X) OCL_FUNCTIONS_20(X) OCL_FUNCTIONS_21(X) OCL_FUNCTIONS_22(X) OCL_FUNCTIONS_30(X)
namespace api {
#define X(f) inline f##_fn f = nullptr;
OCL_FUNCTIONS(X)
#undef X
}
using namespace api;

struct ClError : std::runtime_error { using runtime_error::runtime_error; };   // a call or command failed; the device may be broken, see Cl::alive
void clCheck(cl_int r, const char* what);                        // throws ClError, or DeviceLost if the driver says so
#define CL(x) ::ocl::clCheck((x), #x)
// For functions that return an object and report the error through a pointer.
template <class F> auto mk(F f) { cl_int r = CL_SUCCESS; auto o = f(&r); clCheck(r, "creating an object"); return o; }

const std::string& kernelSource(std::string_view name);         // generated from kernels/*.cl
const std::vector<uint32_t>& kernelSpirv(std::string_view name); // generated from kernels/*.spvasm

struct Cl {
    Options opt; cl_platform_id plat{}; cl_device_id dev{}; cl_context ctx{}; cl_device_type type = 0;
    int version = 0, deviceVersion = 0; bool images = false;     // 300 = OpenCL 3.0; version is lower if the OpenCL library is older than the device
    std::string name, platName, driver; std::set<std::string> exts, macros;   // reported extensions and OpenCL C feature macros
    std::shared_ptr<std::atomic<bool>> hung = std::make_shared<std::atomic<bool>>(false);   // once set, nothing is released: that could block for ever
    std::atomic<bool> simulateLost{false};
    explicit Cl(const Options&);
    ~Cl();
    Cl(const Cl&) = delete;
    std::string missing(const std::string& need) const;          // why a requirement is not met, or empty
    template <class T> T info(cl_device_info i) const { T v{}; if (clGetDeviceInfo(dev, i, sizeof v, &v, nullptr) != CL_SUCCESS) return T{}; return v; }   // zero if the device does not know the question
    std::string text(cl_device_info i) const;
    std::string stdFlag() const { return deviceVersion >= 300 ? "-cl-std=CL3.0" : deviceVersion >= 200 ? "-cl-std=CL2.0" : "-cl-std=CL1.2"; }
    template <class F> F ext(const char* n) const { auto f = (F)clGetExtensionFunctionAddressForPlatform(plat, n); if (!f) throw std::runtime_error(std::string("the driver reports the extension but has no ") + n); return f; }
    void wait(cl_event e) const;                                 // with --gpu-timeout; throws DeviceHung, or the command's error
    bool alive() const;                                          // does a new queue still work? Drivers report faults with many different codes
    template <class F> void guard(F f) const { try { f(); } catch (ClError& e) { if (!alive()) throw DeviceLost(e.what()); throw; } }
};
struct Buf { cl_mem m{}; size_t size = 0; };
struct Img { cl_mem m{}; size_t w = 0, h = 0; };
struct Local { size_t size; };                                   // a __local kernel argument

class Env;
// How a kernel of at least 20 ms was timed by the driver, compared with the program's own clock.
struct KernelClock { double wallMs = 0, reportedMs = 0; bool ordered = false; bool usable() const { return ordered && reportedMs > wallMs * .25; } };
KernelClock testKernelClock(Env&);

class Env {
    std::vector<std::function<void()>> trash_; std::deque<cl_event> events_; std::vector<cl_command_queue> queues_; std::string err_;
    void corrupt(void* p, size_t n) const { if (inject) for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] ^= 0x5A; }
    void arg(cl_kernel k, cl_uint i, const Buf& b) { CL(clSetKernelArg(k, i, sizeof b.m, &b.m)); }
    void arg(cl_kernel k, cl_uint i, const Img& b) { CL(clSetKernelArg(k, i, sizeof b.m, &b.m)); }
    void arg(cl_kernel k, cl_uint i, const Local& l) { CL(clSetKernelArg(k, i, l.size, nullptr)); }
    template <class T> void arg(cl_kernel k, cl_uint i, const T& v) { static_assert(std::is_trivially_copyable_v<T>); CL(clSetKernelArg(k, i, sizeof v, &v)); }
public:
    Cl& cl; cl_command_queue q{}; bool inject = false; std::shared_ptr<Witness> seen = std::make_shared<Witness>();
    std::function<void(float)> frame;                            // enqueues work, once per game frame
    std::function<void()> check;                                 // compares the results of frame(0)
    explicit Env(Cl&, cl_command_queue_properties = CL_QUEUE_PROFILING_ENABLE);
    ~Env();
    Env(const Env&) = delete;
    void defer(std::function<void()> f) { trash_.push_back(std::move(f)); }
    size_t live() const { return trash_.size(); }

    // --- objects, released when the test ends ---
    Buf buf(size_t size, const void* init = nullptr, cl_mem_flags f = CL_MEM_READ_WRITE);
    template <class T> Buf bufv(const std::vector<T>& v, cl_mem_flags f = CL_MEM_READ_WRITE) { return buf(v.size() * sizeof(T), v.data(), f); }
    Buf out() { auto b = buf(16384); show(b); return b; }         // 4096 values, shown as a 64x64 picture
    Img img(size_t w, size_t h, cl_image_format f = {CL_RGBA, CL_UNORM_INT8}, const void* init = nullptr, cl_mem_flags = CL_MEM_READ_WRITE);
    Img img(cl_image_format, cl_image_desc, const void* init = nullptr, cl_mem_flags = CL_MEM_READ_WRITE);
    cl_mem own(cl_mem m) { defer([m] { clReleaseMemObject(m); }); return m; }
    cl_event own(cl_event e) { defer([e] { clReleaseEvent(e); }); return e; }
    cl_sampler sampler(bool normalized, cl_addressing_mode, cl_filter_mode);
    cl_command_queue queue(cl_command_queue_properties = 0);
    cl_program source(const std::string& name);                  // not yet built
    void build(cl_program, const std::string& options);          // throws with the build log
    cl_program program(const std::string& name, const std::string& options = "");
    cl_kernel kernel(cl_program, const char* fn = "k");
    cl_kernel kernel(const std::string& name, const std::string& options = "") { return kernel(program(name, options)); }

    // --- work ---
    template <class... A> cl_kernel args(cl_kernel k, const A&... a) { cl_uint i = 0; (arg(k, i++, a), ...); return k; }
    cl_event* event() { events_.push_back(nullptr); return &events_.back(); }   // lives until the end of the frame
    cl_event go(cl_kernel, std::vector<size_t> global, std::vector<size_t> local = {}, std::vector<cl_event> after = {}, cl_command_queue = nullptr);
    void sync(cl_command_queue = nullptr);                       // waits for everything in an in-order queue
    void discard();                                              // forgets the events of a frame that failed
    void finish();                                               // waits until nothing queued can still use the test's memory
    double endFrame();                                           // waits, returns the kernels' milliseconds or -1
    void show(const Buf& b) { view_ = b.m; image_ = false; }
    void show(const Img& i) { view_ = i.m; image_ = true; }
    bool picture(std::vector<uint32_t>&);                        // the 64x64 pixels to display, if any

    // --- observations. All of them are corrupted by --inject-fail, so checks must go through these ---
    template <class T> std::vector<T> data(const Buf& b) { std::vector<T> v(b.size / sizeof(T)); read(b, v.data()); corrupt(v.data(), b.size); seen->sawData(v.data(), sizeof(T), v.size()); return v; }
    std::vector<uint32_t> px(const Img&);                        // RGBA8 only
    template <class T> T obs(T v) { corrupt(&v, sizeof v); return v; }
    bool obs(bool v) { return v != inject; }
    void expect(bool ok, const std::string& msg) { if (!ok && err_.empty()) { err_ = msg; seen->failed(); } }
    template <class A, class B> void eq(const A& got, B want, const char* what) { bool ok = got == (A)want; if constexpr (std::is_same_v<A, uint32_t>) seen->checked(got, (A)want, ok, false); if (!ok) expect(false, strf("%s: got %llu, expected %llu", what, (unsigned long long)got, (unsigned long long)want)); }
    void grid(const Buf&, const std::function<uint32_t(uint32_t)>& want, const char* what);
    void raise() { if (!err_.empty()) throw std::runtime_error(std::exchange(err_, {})); }
    void verify();
private:
    void read(const Buf&, void*);
    cl_mem view_{}; bool image_ = false;
};
struct TestDef { int sector; std::string id, name; std::vector<std::string> need, covers; std::function<void(Env&)> fn; };
using Tests = std::vector<TestDef>;
struct Suite { int sector; void (*fill)(Tests&); static std::vector<Suite>& all() { static std::vector<Suite> v; return v; } };
#define OCL_SUITE(n) static void fillSuite##n(Tests&); static const bool regSuite##n = (Suite::all().push_back({n, fillSuite##n}), true); static void fillSuite##n([[maybe_unused]] Tests& T)
}
