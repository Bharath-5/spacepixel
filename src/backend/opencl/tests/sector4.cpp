#include "common.h"
namespace ocl {
static constexpr auto PROF = CL_QUEUE_PROFILING_ENABLE; static constexpr auto OOO = CL_QUEUE_PROFILING_ENABLE | CL_QUEUE_OUT_OF_ORDER_EXEC_MODE_ENABLE;
static cl_int status(cl_event e) { cl_int s = 0; CL(clGetEventInfo(e, CL_EVENT_COMMAND_EXECUTION_STATUS, sizeof s, &s, nullptr)); return s; }
static uint32_t chain(uint32_t i) { uint32_t x = i * 3; for (uint32_t k = 1; k < 6; k++) x = x * (2 * k + 3) + k; return x; }
// Called by the driver. Plain functions, because 32-bit Windows needs a calling convention that lambdas cannot state portably.
static void CL_CALLBACK counted(cl_event, cl_int s, void* p) { std::unique_ptr<std::shared_ptr<std::atomic<int>>> c((std::shared_ptr<std::atomic<int>>*)p); if (s == CL_COMPLETE) ++**c; }
static void CL_CALLBACK fillPattern(void* p) { auto* v = (uint32_t*)*(void**)p; for (uint32_t i = 0; i < 4096; i++) v[i] = pat(i); }
OCL_SUITE(4) {
T.push_back({4, "events", "EVENTS ACROSS QUEUES", {}, {}, [](Env& e) {
    auto out = e.out(); auto f = e.kernel("st_fill"), s = e.kernel("st_step"); auto q2 = e.queue(PROF); e.frame = [=, &e](float) { cl_event last = e.go(e.args(f, out, 3u, 0u), {4096}); for (uint32_t k = 1; k < 6; k++) { CL(clFlush(k & 1 ? e.q : q2)); last = e.go(e.args(s, out, 2 * k + 3, k), {4096}, {}, {last}, k & 1 ? q2 : e.q); } CL(clFlush(q2)); e.sync(q2); }; e.check = [=, &e] { e.grid(out, chain, "commands in event order"); };
}});
T.push_back({4, "out_of_order", "OUT-OF-ORDER QUEUES", {"out-of-order"}, {}, [](Env& e) {
    auto out = e.out(); auto f = e.kernel("st_fill"), s = e.kernel("st_step"); auto q = e.queue(OOO); e.frame = [=, &e](float) { cl_event last = e.go(e.args(f, out, 3u, 0u), {4096}, {}, {}, q); for (uint32_t k = 1; k < 6; k++) last = e.go(e.args(s, out, 2 * k + 3, k), {4096}, {}, {last}, q); e.sync(q); }; e.check = [=, &e] { e.grid(out, chain, "dependencies respected"); };
}});
T.push_back({4, "barriers", "MARKERS AND BARRIERS", {"out-of-order"}, {}, [](Env& e) {
    auto out = e.out(); auto f = e.kernel("st_fill"), s = e.kernel("st_step"); auto q = e.queue(OOO); e.frame = [=, &e](float) { e.go(e.args(f, out, 3u, 0u), {4096}, {}, {}, q); for (uint32_t k = 1; k < 6; k++) { if (k & 1) CL(clEnqueueBarrierWithWaitList(q, 0, nullptr, nullptr)); else { auto m = e.event(); CL(clEnqueueMarkerWithWaitList(q, 0, nullptr, m)); CL(clEnqueueBarrierWithWaitList(q, 1, m, nullptr)); } e.go(e.args(s, out, 2 * k + 3, k), {4096}, {}, {}, q); } e.sync(q); }; e.check = [=, &e] { e.grid(out, chain, "order kept by barriers alone"); };
}});
T.push_back({4, "user_events", "USER EVENTS", {}, {}, [](Env& e) {
    auto out = e.out(); auto k = e.args(e.kernel("pat"), out, 0u); e.check = [=, &e] { auto u = mk([&](cl_int* r) { return clCreateUserEvent(e.cl.ctx, r); }); std::unique_ptr<_cl_event, void (*)(cl_event)> g(u, [](cl_event x) { clSetUserEventStatus(x, CL_COMPLETE); clReleaseEvent(x); });   // if a check throws, the queue must not wait for ever
        cl_event r = e.go(k, {4096}, {}, {u}); CL(clFlush(e.q)); std::this_thread::sleep_for(std::chrono::milliseconds(5)); cl_int before = status(r); CL(clSetUserEventStatus(u, CL_COMPLETE)); e.cl.wait(r); e.expect(e.obs(before != CL_COMPLETE), "the kernel ran before the program allowed it"); e.grid(out, pat, "kernel released by the program"); };
}});
T.push_back({4, "callbacks", "EVENT CALLBACKS", {}, {}, [](Env& e) {
    auto out = e.out(); auto k = e.args(e.kernel("pat"), out, 0u); auto n = std::make_shared<std::atomic<int>>(0); e.check = [=, &e] { *n = 0; for (int i = 0; i < 4; i++) CL(clSetEventCallback(e.go(k, {4096}), CL_COMPLETE, counted, new std::shared_ptr<std::atomic<int>>(n))); e.sync(); for (int t = 0; t < 1000 && *n < 4; t++) std::this_thread::sleep_for(std::chrono::milliseconds(1)); e.eq(e.obs((int)*n), 4, "callbacks received"); };
}});
T.push_back({4, "profiling", "COMMAND PROFILING", {}, {}, [](Env& e) {
    e.check = [&e] { auto c = testKernelClock(e); e.expect(e.obs(c.ordered), "times are not in the order queued, submitted, started, ended"); e.expect(e.obs(c.usable()), strf("the driver says a kernel took %.3f ms, but it took %.1f ms", c.reportedMs, c.wallMs)); };
}});
T.push_back({4, "device_timer", "DEVICE AND HOST TIMERS", {"timer"}, {}, [](Env& e) {
    auto out = e.out(); auto k = e.args(e.kernel("pat"), out, 0u); e.check = [=, &e] { cl_ulong d0, h0, d1, h1, s = 0; CL(clGetDeviceAndHostTimer(e.cl.dev, &d0, &h0)); cl_event ev = e.go(k, {4096}); e.sync(); CL(clGetEventProfilingInfo(ev, CL_PROFILING_COMMAND_START, 8, &s, nullptr)); CL(clGetDeviceAndHostTimer(e.cl.dev, &d1, &h1)); e.expect(e.obs(d1 > d0 && h1 > h0), "a timer went backwards"); e.expect(e.obs(s + 1000000 >= d0 && s <= d1 + 1000000), "the kernel's start time is outside the measured period"); };
}});
T.push_back({4, "native_kernel", "NATIVE KERNELS", {"native"}, {}, [](Env& e) {
    auto out = e.out(); e.frame = [=, &e](float) { struct A { void* p; } a{nullptr}; const void* loc = &a.p; CL(clEnqueueNativeKernel(e.q, fillPattern, &a, sizeof a, 1, &out.m, &loc, 0, nullptr, nullptr)); }; e.check = [=, &e] { e.grid(out, pat, "C++ function run by the queue"); };
}});
T.push_back({4, "sub_devices", "SUB-DEVICES", {"partition"}, {}, [](Env& e) {
    auto out = e.out(); e.check = [=, &e] {
        cl_uint units = e.cl.info<cl_uint>(CL_DEVICE_MAX_COMPUTE_UNITS); cl_device_partition_property pp[] = {CL_DEVICE_PARTITION_EQUALLY, (cl_device_partition_property)(units / 2), 0}; cl_uint n = 0; CL(clCreateSubDevices(e.cl.dev, pp, 0, nullptr, &n)); std::vector<cl_device_id> d(n); CL(clCreateSubDevices(e.cl.dev, pp, n, d.data(), nullptr));
        struct Free { std::vector<std::function<void()>> f; ~Free() { while (!f.empty()) { f.back()(); f.pop_back(); } } } t; for (auto x : d) t.f.push_back([x] { clReleaseDevice(x); }); e.expect(e.obs(n >= 2), "fewer than two sub-devices"); if (n < 2) return;
        auto c = mk([&](cl_int* r) { return clCreateContext(nullptr, 2, d.data(), nullptr, nullptr, r); }); t.f.push_back([c] { clReleaseContext(c); }); auto& src = kernelSource("pat"); const char* s = src.c_str(); auto p = mk([&](cl_int* r) { return clCreateProgramWithSource(c, 1, &s, nullptr, r); }); t.f.push_back([p] { clReleaseProgram(p); }); CL(clBuildProgram(p, 2, d.data(), "", nullptr, nullptr));
        std::vector<uint32_t> got(4096); for (cl_uint i = 0; i < 2; i++) { auto q = mk([&](cl_int* r) { return clCreateCommandQueue(c, d[i], 0, r); }); t.f.push_back([q] { clReleaseCommandQueue(q); }); auto b = mk([&](cl_int* r) { return clCreateBuffer(c, CL_MEM_READ_WRITE, 16384, nullptr, r); }); t.f.push_back([b] { clReleaseMemObject(b); }); auto k = mk([&](cl_int* r) { return clCreateKernel(p, "k", r); }); t.f.push_back([k] { clReleaseKernel(k); }); cl_uint z = 0; CL(clSetKernelArg(k, 0, sizeof b, &b)); CL(clSetKernelArg(k, 1, 4, &z)); size_t o = i * 2048, g = 2048; CL(clEnqueueNDRangeKernel(q, k, 1, &o, &g, nullptr, 0, nullptr, nullptr)); CL(clEnqueueReadBuffer(q, b, CL_TRUE, o * 4, 8192, &got[o], 0, nullptr, nullptr)); }
        CL(clEnqueueWriteBuffer(e.q, out.m, CL_TRUE, 0, 16384, got.data(), 0, nullptr, nullptr)); e.grid(out, pat, "each half computed by its own sub-device");
    };
}});
T.push_back({4, "migration", "MEMORY MIGRATION", {}, {}, [](Env& e) { auto src = e.bufv(pattern()), out = e.out(); auto k = e.args(e.kernel("copy"), out, src); e.frame = [=, &e](float) { CL(clEnqueueMigrateMemObjects(e.q, 1, &src.m, CL_MIGRATE_MEM_OBJECT_HOST, 0, nullptr, nullptr)); CL(clEnqueueMigrateMemObjects(e.q, 1, &src.m, 0, 0, nullptr, nullptr)); e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "contents after moving to the host and back"); }; }});
}
}
