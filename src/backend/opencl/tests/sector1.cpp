#include "common.h"
namespace ocl {
OCL_SUITE(1) {
T.push_back({1, "kernel_basic", "RUNNING A KERNEL", {}, {}, [](Env& e) { auto out = e.out(); auto k = e.kernel("pat"); e.frame = [=, &e](float t) { e.go(e.args(k, out, shift(t)), {4096}); }; e.check = [=, &e] { e.grid(out, pat, "kernel output"); }; }});
T.push_back({1, "buffer_copy", "BUFFER COPIES", {}, {}, [](Env& e) {
    auto src = e.bufv(pattern()), out = e.out(); e.frame = [=, &e](float) { CL(clEnqueueCopyBuffer(e.q, src.m, out.m, 0, 8192, 8192, 0, nullptr, nullptr)); CL(clEnqueueCopyBuffer(e.q, src.m, out.m, 8192, 0, 8192, 0, nullptr, nullptr)); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat((i + 2048) & 4095); }, "swapped halves"); };
}});
T.push_back({1, "buffer_fill", "BUFFER FILLS", {}, {}, [](Env& e) {
    auto out = e.out(); e.frame = [=, &e](float) { cl_uint a = 0xff20c040; cl_uint4 b = {{0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff}}; CL(clEnqueueFillBuffer(e.q, out.m, &a, 4, 0, 8192, 0, nullptr, nullptr)); CL(clEnqueueFillBuffer(e.q, out.m, &b, 16, 8192, 8192, 0, nullptr, nullptr)); };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { const uint32_t b[4] = {0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff}; return i < 2048 ? 0xff20c040 : b[i & 3]; }, "4 and 16 byte patterns"); };
}});
T.push_back({1, "buffer_rect", "RECTANGULAR COPIES", {}, {}, [](Env& e) {   // the four quadrants of the picture change places
    auto src = e.bufv(pattern()), out = e.out(); e.frame = [=, &e](float) { for (size_t y : {0, 32}) for (size_t x : {0, 128}) { size_t a[3] = {x, y, 0}, b[3] = {128 - x, 32 - y, 0}, r[3] = {128, 32, 1}; CL(clEnqueueCopyBufferRect(e.q, src.m, out.m, a, b, r, 256, 0, 256, 0, 0, nullptr, nullptr)); } };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i ^ (32 + 32 * 64)); }, "exchanged quadrants"); std::vector<uint32_t> h(256); size_t a[3] = {64, 8, 0}, o[3] = {}, r[3] = {64, 16, 1}; CL(clEnqueueReadBufferRect(e.q, src.m, CL_TRUE, a, o, r, 256, 0, 64, 0, h.data(), 0, nullptr, nullptr)); for (uint32_t i = 0; i < 256; i++) e.eq(e.obs(h[i]), pat((8 + i / 16) * 64 + 16 + i % 16), "rectangle read back"); };
}});
T.push_back({1, "sub_buffers", "SUB-BUFFERS", {}, {}, [](Env& e) {
    auto out = e.out(); Buf half[2]; for (size_t k = 0; k < 2; k++) { cl_buffer_region r{k * 8192, 8192}; half[k] = {e.own(mk([&](cl_int* c) { return clCreateSubBuffer(out.m, CL_MEM_READ_WRITE, CL_BUFFER_CREATE_TYPE_REGION, &r, c); })), 8192}; }
    auto k = e.kernel("pat"); e.frame = [=, &e](float) { for (uint32_t i = 0; i < 2; i++) e.go(e.args(k, half[i], i * 16), {2048}, {64}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { uint32_t p = pat(i & 2047); return i < 2048 ? p : (p & 0xff00ff00) | ((p + 16) & 255) | ((p + (16 << 16)) & 0xff0000); }, "each half written through its own buffer"); };
}});
T.push_back({1, "map_buffer", "MAPPED BUFFERS", {}, {}, [](Env& e) {
    auto a = e.buf(16384, nullptr, CL_MEM_READ_WRITE | CL_MEM_ALLOC_HOST_PTR), out = e.out(); auto k = e.args(e.kernel("copy"), out, a);
    e.frame = [=, &e](float t) { auto ev = e.event(); auto* p = (uint32_t*)mk([&](cl_int* r) { return clEnqueueMapBuffer(e.q, a.m, CL_FALSE, CL_MAP_WRITE_INVALIDATE_REGION, 0, 16384, 0, nullptr, ev, r); }); CL(clFlush(e.q)); e.cl.wait(*ev); for (uint32_t i = 0; i < 4096; i++) p[i] = pat((i + shift(t)) & 4095); CL(clEnqueueUnmapMemObject(e.q, a.m, p, 0, nullptr, nullptr)); e.go(k, {4096}); };
    e.check = [=, &e] { e.grid(out, pat, "values written through the mapping"); };
}});
T.push_back({1, "host_memory", "KERNELS ON HOST MEMORY", {}, {}, [](Env& e) {
    auto* host = (uint32_t*)alignedAlloc(4096, 16384); if (!host) throw std::bad_alloc(); e.defer([host] { alignedFree(host); }); std::memset(host, 0, 16384);
    Buf b{e.own(mk([&](cl_int* r) { return clCreateBuffer(e.cl.ctx, CL_MEM_USE_HOST_PTR | CL_MEM_READ_WRITE, 16384, host, r); })), 16384}; e.show(b); auto k = e.args(e.kernel("pat"), b, 0u); e.frame = [=, &e](float) { e.go(k, {4096}); };
    e.check = [=, &e] { auto ev = e.event(); void* p = mk([&](cl_int* r) { return clEnqueueMapBuffer(e.q, b.m, CL_FALSE, CL_MAP_READ, 0, 16384, 0, nullptr, ev, r); }); CL(clFlush(e.q)); e.cl.wait(*ev); e.expect(e.obs(p == host), "the mapping is not the program's own memory"); for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs(host[i]), pat(i), "value in host memory"); CL(clEnqueueUnmapMemObject(e.q, b.m, p, 0, nullptr, nullptr)); };
}});
T.push_back({1, "kernel_args", "KERNEL ARGUMENTS", {}, {}, [](Env& e) {
    struct S { cl_uint a; cl_float b; cl_uchar4 c; } s{7, 1.5f, {{1, 2, 3, 4}}}; cl_float4 v{{1, 2, 3, 4}}; std::vector<uint32_t> table{1, 2, 4, 8, 16, 32, 64, 128}; auto out = e.out(), tb = e.bufv(table, CL_MEM_READ_ONLY); auto k = e.args(e.kernel("args"), out, s, v, tb, Local{256}, (cl_ulong)0x123456789abcdefull);
    e.frame = [=, &e](float) { e.go(k, {4096}, {64}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i) ^ (1u << ((63 - (i & 63)) & 7)); }, "struct, vector, constant, local and 64-bit arguments"); };
}});
T.push_back({1, "build_options", "PROGRAM BUILD OPTIONS", {}, {}, [](Env& e) { simple(e, "options", [](uint32_t i) { return pat(i) + 21; }, "values from macros", {64}, "-DMODE=3 -D VALUE=7 -cl-mad-enable"); }});
T.push_back({1, "build_errors", "PROGRAM BUILD ERRORS", {}, {}, [](Env& e) {
    e.check = [&e] { cl_program p = e.source("broken"); cl_int r = clBuildProgram(p, 1, &e.cl.dev, "", nullptr, nullptr); size_t n = 0; clGetProgramBuildInfo(p, e.cl.dev, CL_PROGRAM_BUILD_LOG, 0, nullptr, &n); cl_build_status s = 0; clGetProgramBuildInfo(p, e.cl.dev, CL_PROGRAM_BUILD_STATUS, sizeof s, &s, nullptr); e.expect(e.obs(r == CL_BUILD_PROGRAM_FAILURE && s == CL_BUILD_ERROR), strf("a broken kernel gave error %d and status %d", r, s)); e.expect(e.obs(n > 2), "no build log"); };
}});
T.push_back({1, "program_binaries", "PROGRAM BINARIES", {}, {}, [](Env& e) {
    auto p = e.program("pat"); size_t n = 0; CL(clGetProgramInfo(p, CL_PROGRAM_BINARY_SIZES, sizeof n, &n, nullptr)); if (!n) throw SkipTest("the driver returns no binaries"); std::vector<unsigned char> b(n); unsigned char* bp = b.data(); CL(clGetProgramInfo(p, CL_PROGRAM_BINARIES, sizeof bp, &bp, nullptr));
    const unsigned char* cp = b.data(); cl_int st = 0; auto q = mk([&](cl_int* r) { return clCreateProgramWithBinary(e.cl.ctx, 1, &e.cl.dev, &n, &cp, &st, r); }); e.defer([q] { clReleaseProgram(q); }); CL(st); CL(clBuildProgram(q, 1, &e.cl.dev, "", nullptr, nullptr)); auto out = e.out(); auto k = e.args(e.kernel(q), out, 0u); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "kernel loaded from a binary"); };
}});
T.push_back({1, "compile_and_link", "COMPILING AND LINKING", {}, {}, [](Env& e) {
    auto a = e.source("link_main"), b = e.source("link_lib"), h = e.source("link_header"); const char* hn = "shared.clh"; auto f = e.cl.stdFlag(); CL(clCompileProgram(a, 1, &e.cl.dev, f.c_str(), 1, &h, &hn, nullptr, nullptr)); CL(clCompileProgram(b, 1, &e.cl.dev, f.c_str(), 0, nullptr, nullptr, nullptr, nullptr));
    cl_program in[2] = {a, b}; auto p = mk([&](cl_int* r) { return clLinkProgram(e.cl.ctx, 1, &e.cl.dev, "", 2, in, nullptr, nullptr, r); }); e.defer([p] { clReleaseProgram(p); }); auto out = e.out(); auto k = e.args(e.kernel(p), out); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return i * 3 + 8; }, "function and header from other sources"); };
}});
T.push_back({1, "kernel_info", "KERNEL INFORMATION", {}, {}, [](Env& e) {
    e.check = [&e] { auto k = e.kernel("args", "-cl-kernel-arg-info"); cl_uint n = 0; CL(clGetKernelInfo(k, CL_KERNEL_NUM_ARGS, 4, &n, nullptr)); e.eq(e.obs(n), 6u, "argument count"); cl_kernel_arg_address_qualifier q = 0; CL(clGetKernelArgInfo(k, 3, CL_KERNEL_ARG_ADDRESS_QUALIFIER, sizeof q, &q, nullptr)); e.expect(e.obs(q == CL_KERNEL_ARG_ADDRESS_CONSTANT), "table is not a constant argument"); char s[64] = {}; CL(clGetKernelArgInfo(k, 5, CL_KERNEL_ARG_NAME, sizeof s, s, nullptr)); e.expect(e.obs(!std::strcmp(s, "big")), std::string("argument 5 is called ") + s); };
}});
T.push_back({1, "clone_kernel", "CLONED KERNELS", {"cl:2.1"}, {}, [](Env& e) {   // the clone keeps its arguments when the original changes
    auto out = e.out(), other = e.buf(16384); auto k = e.args(e.kernel("pat"), out, 0u); auto c = mk([&](cl_int* r) { return clCloneKernel(k, r); }); e.defer([c] { clReleaseKernel(c); }); e.args(k, other, 9u); e.frame = [=, &e](float) { e.go(c, {4096}); e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "output of the clone"); };
}});
}
}
