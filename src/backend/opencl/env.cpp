#include "backend/opencl/cl.h"
#include <chrono>
#include <ranges>

namespace ocl {
Env::Env(Cl& c, cl_command_queue_properties p) : cl(c) { q = queue(p); }
Env::~Env() { try { finish(); } catch (std::exception&) {} if (*cl.hung) return; discard(); for (auto& f : std::views::reverse(trash_)) f(); }

Buf Env::buf(size_t n, const void* init, cl_mem_flags f) { if (init) f |= CL_MEM_COPY_HOST_PTR; return {own(mk([&](cl_int* r) { return clCreateBuffer(cl.ctx, f, n, const_cast<void*>(init), r); })), n}; }
Img Env::img(cl_image_format f, cl_image_desc d, const void* init, cl_mem_flags fl) {
    if (init) fl |= CL_MEM_COPY_HOST_PTR; auto m = own(mk([&](cl_int* r) { return clCreateImage(cl.ctx, fl, &f, &d, const_cast<void*>(init), r); })); return {m, d.image_width, d.image_height};
}
Img Env::img(size_t w, size_t h, cl_image_format f, const void* init, cl_mem_flags fl) { cl_image_desc d{}; d.image_type = CL_MEM_OBJECT_IMAGE2D; d.image_width = w; d.image_height = h; return img(f, d, init, fl); }
cl_sampler Env::sampler(bool n, cl_addressing_mode a, cl_filter_mode f) {
    auto s = mk([&](cl_int* r) { if (cl.version >= 200) { cl_sampler_properties p[] = {CL_SAMPLER_NORMALIZED_COORDS, n, CL_SAMPLER_ADDRESSING_MODE, a, CL_SAMPLER_FILTER_MODE, f, 0}; return clCreateSamplerWithProperties(cl.ctx, p, r); } return clCreateSampler(cl.ctx, n, a, f, r); });
    defer([s] { clReleaseSampler(s); }); return s;
}
cl_command_queue Env::queue(cl_command_queue_properties p) {
    auto x = mk([&](cl_int* r) { if (cl.version >= 200) { cl_queue_properties l[] = {CL_QUEUE_PROPERTIES, p, 0}; return clCreateCommandQueueWithProperties(cl.ctx, cl.dev, l, r); } return clCreateCommandQueue(cl.ctx, cl.dev, p, r); });
    if (!(p & CL_QUEUE_ON_DEVICE)) queues_.push_back(x); defer([x] { clReleaseCommandQueue(x); }); return x;
}
cl_program Env::source(const std::string& n) { auto& s = kernelSource(n); const char* p = s.c_str(); size_t l = s.size(); auto g = mk([&](cl_int* r) { return clCreateProgramWithSource(cl.ctx, 1, &p, &l, r); }); defer([g] { clReleaseProgram(g); }); return g; }
void Env::build(cl_program p, const std::string& o) {
    cl_int r = clBuildProgram(p, 1, &cl.dev, (cl.stdFlag() + " " + o).c_str(), nullptr, nullptr); if (r == CL_SUCCESS) return;
    size_t n = 0; clGetProgramBuildInfo(p, cl.dev, CL_PROGRAM_BUILD_LOG, 0, nullptr, &n); std::string s(n, 0); clGetProgramBuildInfo(p, cl.dev, CL_PROGRAM_BUILD_LOG, n, s.data(), nullptr); if (auto at = s.find("rror"); at != std::string::npos) s = s.substr(at ? at - 1 : 0);   // warnings come first and would hide the reason
    throw std::runtime_error(strf("kernel does not build (%d): %.600s", r, s.c_str()));
}
cl_program Env::program(const std::string& n, const std::string& o) { auto p = source(n); build(p, o); return p; }
cl_kernel Env::kernel(cl_program p, const char* fn) { auto k = mk([&](cl_int* r) { return clCreateKernel(p, fn, r); }); defer([k] { clReleaseKernel(k); }); return k; }

cl_event Env::go(cl_kernel k, std::vector<size_t> g, std::vector<size_t> l, std::vector<cl_event> after, cl_command_queue on) {
    auto e = event(); CL(clEnqueueNDRangeKernel(on ? on : q, k, (cl_uint)g.size(), nullptr, g.data(), l.empty() ? nullptr : l.data(), (cl_uint)after.size(), after.empty() ? nullptr : after.data(), e)); return *e;
}
void Env::sync(cl_command_queue on) { on = on ? on : q; cl_event e; CL(clEnqueueMarkerWithWaitList(on, 0, nullptr, &e)); std::unique_ptr<_cl_event, void (*)(cl_event)> g(e, [](cl_event x) { clReleaseEvent(x); }); CL(clFlush(on)); try { cl.wait(e); } catch (DeviceHung&) { (void)g.release(); throw; } }
void Env::discard() { for (auto e : events_) if (e) clReleaseEvent(e); events_.clear(); }
void Env::finish() { if (*cl.hung) return; for (auto x : std::exchange(queues_, {})) try { sync(x); } catch (ClError&) {} }   // a failed command has ended, too
KernelClock testKernelClock(Env& e) {
    using Clock = std::chrono::steady_clock; constexpr size_t N = 65536; auto out = e.buf(N * 4); auto k = e.kernel("st_hash"); KernelClock r;
    e.go(e.args(k, out, 1u, 1u), {N}); e.sync();   // the first run may include compiling
    int tries = 0;
    for (cl_uint rounds = 256; rounds < 1u << 30; rounds *= 2) {
        auto t0 = Clock::now(); cl_event ev = e.go(e.args(k, out, 1u, rounds), {N}); e.sync(); r.wallMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); if (r.wallMs < 20) continue;
        cl_ulong t[4]; cl_profiling_info n[4] = {CL_PROFILING_COMMAND_QUEUED, CL_PROFILING_COMMAND_SUBMIT, CL_PROFILING_COMMAND_START, CL_PROFILING_COMMAND_END}; for (int i = 0; i < 4; i++) CL(clGetEventProfilingInfo(ev, n[i], 8, &t[i], nullptr));
        r.ordered = t[0] <= t[1] && t[1] <= t[2] && t[2] < t[3]; r.reportedMs = (double)(t[3] - t[2]) / 1e6;
        if (r.usable() || ++tries == 3) break;   // a busy computer can delay one measurement
    }
    return r;
}
double Env::endFrame() {
    double ns = 0;
    try { sync(); while (!events_.empty()) {
        cl_event e = events_.front(); if (e) {
            cl.wait(e); cl_ulong a = 0, b = 0; cl_command_type t = 0; clGetEventInfo(e, CL_EVENT_COMMAND_TYPE, sizeof t, &t, nullptr);
            if (t == CL_COMMAND_NDRANGE_KERNEL && clGetEventProfilingInfo(e, CL_PROFILING_COMMAND_START, 8, &a, nullptr) == CL_SUCCESS && clGetEventProfilingInfo(e, CL_PROFILING_COMMAND_END, 8, &b, nullptr) == CL_SUCCESS && b > a) ns += (double)(b - a);
            clReleaseEvent(e);
        }
        events_.pop_front();
    } } catch (DeviceHung&) { throw; } catch (...) { discard(); throw; }   // a failed event must not fail the next frame as well
    return ns > 0 ? ns / 1e6 : -1;
}
void Env::read(const Buf& b, void* p) { cl_event e; CL(clEnqueueReadBuffer(q, b.m, CL_FALSE, 0, b.size, p, 0, nullptr, &e)); CL(clFlush(q)); cl.wait(e); clReleaseEvent(e); }
std::vector<uint32_t> Env::px(const Img& i) { std::vector<uint32_t> v(i.w * i.h); size_t o[3] = {}, r[3] = {i.w, i.h, 1}; cl_event e; CL(clEnqueueReadImage(q, i.m, CL_FALSE, o, r, 0, 0, v.data(), 0, nullptr, &e)); CL(clFlush(q)); cl.wait(e); clReleaseEvent(e); corrupt(v.data(), v.size() * 4); seen->saw(v.data(), 4, i.w, i.h); return v; }
bool Env::picture(std::vector<uint32_t>& v) { if (!view_) return false; bool bad = std::exchange(inject, false); if (image_) v = px(Img{view_, 64, 64}); else { v.resize(4096); read(Buf{view_, 16384}, v.data()); } inject = bad; return true; }
void Env::grid(const Buf& b, const std::function<uint32_t(uint32_t)>& f, const char* what) {
    auto v = data<uint32_t>(b); bool same = true; for (uint32_t i = 0; i < v.size() && same; i++) same = v[i] == f(i);
    if (!same) for (uint32_t i = 0; i < v.size(); i++) { uint32_t w = f(i); seen->checked(v[i], w, v[i] == w, false); }
    for (uint32_t i = 0; i < v.size() && !same; i++) if (v[i] != f(i)) return expect(false, strf("%s: element %u is 0x%08x, expected 0x%08x", what, i, v[i], f(i)));
}
void Env::verify() { raise(); if (frame) { frame(0); endFrame(); } if (!check) throw std::logic_error("test has no check"); check(); raise(); }
}
