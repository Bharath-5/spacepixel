// Checks how the OpenCL helpers deal with errors. Uses the CPU driver.
#include "backend/opencl/cl.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace ocl;
static void require(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) std::exit(1); }
template <class E, class F> static bool throws(F f) { // exactly E or derived
    try { f(); } catch (E&) { return true; } catch (...) {} return false; }
static cl_int CL_API_CALL refuse(cl_command_queue, cl_mem, const void*, size_t, size_t, size_t, cl_uint, const cl_event*, cl_event*) { return CL_OUT_OF_RESOURCES; }
int main() {
    Options o; o.device = "cpu"; Cl cl(o);
    {   // one failed command must not fail the frames after it
        Env e(cl); auto out = e.out(); auto k = e.args(e.kernel("pat"), out, 0u); auto q2 = e.queue(CL_QUEUE_PROFILING_ENABLE);
        auto bad = e.own(mk([&](cl_int* r) { return clCreateUserEvent(cl.ctx, r); })); e.go(k, {4096}, {}, {bad}, q2); CL(clFlush(q2)); CL(clSetUserEventStatus(bad, CL_OUT_OF_RESOURCES));
        require(throws<ClError>([&] { e.endFrame(); }), "a failed command is reported");
        e.go(k, {4096}); require(!throws<std::runtime_error>([&] { e.endFrame(); }), "the next frame is clean");
    }
    {   // memory is released only after the queue has finished with it
        static bool freed; freed = false; auto u = mk([&](cl_int* r) { return clCreateUserEvent(cl.ctx, r); }); std::atomic<bool> early{false};
        std::thread t; { Env e(cl); auto out = e.out(); e.defer([] { freed = true; }); auto k = e.args(e.kernel("pat"), out, 0u); e.go(k, {4096}, {}, {u}); CL(clFlush(e.q)); t = std::thread([&] { std::this_thread::sleep_for(std::chrono::milliseconds(100)); early = freed; clSetUserEventStatus(u, CL_COMPLETE); }); }
        t.join(); clReleaseEvent(u); require(freed && !early, "memory outlives the commands that use it");
    }
    require(cl.alive(), "a working device is recognised");
    require(throws<ClError>([&] { cl.guard([] { throw ClError("x"); }); }), "an ordinary error stays one");
    {   // a driver that refuses everything after a fault, without ever saying that the device is gone
        auto real = std::exchange(api::clEnqueueFillBuffer, refuse);
        require(throws<DeviceLost>([&] { cl.guard([] { throw ClError("x"); }); }), "a broken device is recognised"); api::clEnqueueFillBuffer = real;
    }
    { Env e(cl); require(testKernelClock(e).usable(), "the kernel clock is accepted"); }
}
