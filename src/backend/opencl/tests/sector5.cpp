#include "common.h"
namespace ocl {
static void* svm(Env& e, size_t n, cl_svm_mem_flags f = CL_MEM_READ_WRITE) { void* p = clSVMAlloc(e.cl.ctx, f, n, 0); if (!p) throw std::runtime_error("clSVMAlloc returned nothing"); auto c = e.cl.ctx; e.defer([c, p] { clSVMFree(c, p); }); return p; }
static void withMap(Env& e, void* p, size_t n, const std::function<void()>& f) { auto ev = e.event(); CL(clEnqueueSVMMap(e.q, CL_FALSE, CL_MAP_READ | CL_MAP_WRITE, p, n, 0, nullptr, ev)); CL(clFlush(e.q)); e.cl.wait(*ev); f(); CL(clEnqueueSVMUnmap(e.q, p, 0, nullptr, nullptr)); }
static void spirv(Env& e, bool spec, uint32_t mul) {
    if (e.cl.info<cl_uint>(CL_DEVICE_ADDRESS_BITS) != 64) throw SkipTest("the SPIR-V module is for 64-bit devices"); auto& w = kernelSpirv("scale"); auto p = mk([&](cl_int* r) { return clCreateProgramWithIL(e.cl.ctx, w.data(), w.size() * 4, r); }); e.defer([p] { clReleaseProgram(p); }); if (spec) CL(clSetProgramSpecializationConstant(p, 7, 4, &mul)); e.build(p, "");
    auto out = e.out(); auto k = e.args(e.kernel(p), out); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, [mul](uint32_t i) { return 0xff000000u | (i * mul + 5); }, "SPIR-V kernel output"); };
}
OCL_SUITE(5) {
T.push_back({5, "svm_coarse", "SHARED VIRTUAL MEMORY", {"svm-coarse"}, {}, [](Env& e) {   // a structure holding a pointer, followed by the kernel
    struct S { uint32_t* p; cl_uint add; }; auto* v = (uint32_t*)svm(e, 16384); auto* s = (S*)svm(e, sizeof(S)); withMap(e, v, 16384, [&] { for (uint32_t i = 0; i < 4096; i++) v[i] = pat(i); }); withMap(e, s, sizeof(S), [&] { s->p = v; s->add = 5; }); auto out = e.out(); auto k = e.kernel("svm_struct"); CL(clSetKernelArgSVMPointer(k, 0, s)); CL(clSetKernelArg(k, 1, sizeof out.m, &out.m)); void* used[] = {v}; CL(clSetKernelExecInfo(k, CL_KERNEL_EXEC_INFO_SVM_PTRS, sizeof used, used));
    e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i) + 5; }, "values reached through a shared pointer"); };
}});
T.push_back({5, "svm_commands", "SHARED MEMORY COMMANDS", {"svm-coarse"}, {}, [](Env& e) {
    auto *a = (uint32_t*)svm(e, 16384), *b = (uint32_t*)svm(e, 16384); e.frame = [=, &e](float) { cl_uint f = 0xff305070; CL(clEnqueueSVMMemFill(e.q, a, &f, 4, 16384, 0, nullptr, nullptr)); CL(clEnqueueSVMMemcpy(e.q, CL_FALSE, b, a, 16384, 0, nullptr, nullptr)); }; e.check = [=, &e] { withMap(e, b, 16384, [&] { for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs(b[i]), 0xff305070u, "filled and copied value"); }); };
}});
T.push_back({5, "svm_fine", "FINE-GRAINED SHARED MEMORY", {"svm-fine"}, {}, [](Env& e) {   // no mapping: both sides use the memory directly
    auto* v = (uint32_t*)svm(e, 16384, CL_MEM_READ_WRITE | CL_MEM_SVM_FINE_GRAIN_BUFFER); auto k = e.kernel("svm_inc"); CL(clSetKernelArgSVMPointer(k, 0, v)); e.frame = [=, &e](float) { for (uint32_t i = 0; i < 4096; i++) v[i] = i; e.go(k, {4096}); e.sync(); }; e.check = [=, &e] { for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs(v[i]), i * 3 + 1, "value"); };
}});
T.push_back({5, "svm_system", "KERNELS ON ORDINARY POINTERS", {"svm-system"}, {}, [](Env& e) { auto v = std::make_shared<std::vector<uint32_t>>(4096); auto k = e.kernel("svm_inc"); CL(clSetKernelArgSVMPointer(k, 0, v->data())); e.frame = [=, &e](float) { for (uint32_t i = 0; i < 4096; i++) (*v)[i] = i; e.go(k, {4096}); e.sync(); }; e.check = [=, &e] { for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs((*v)[i]), i * 3 + 1, "value"); }; }});
T.push_back({5, "c11_atomics", "C11 ATOMICS", {"cl:2.0"}, {}, [](Env& e) { auto out = e.out(); auto k = e.args(e.kernel("c11_local"), out, Local{4}); e.frame = [=, &e](float) { e.go(k, {4096}, {64}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return 2080 + i; }, "sum per work-group"); }; }});
T.push_back({5, "acquire_release", "ACQUIRE AND RELEASE ORDERING", {"__opencl_c_atomic_order_acq_rel", "__opencl_c_atomic_scope_device"}, {}, [](Env& e) {
    auto d = e.buf(16384), r = e.buf(4097 * 4), out = e.out(); auto k = e.args(e.kernel("c11_device"), d, r, out); e.frame = [=, &e](float) { cl_uint z = 0; CL(clEnqueueFillBuffer(e.q, d.m, &z, 4, 0, d.size, 0, nullptr, nullptr)); CL(clEnqueueFillBuffer(e.q, r.m, &z, 4, 0, r.size, 0, nullptr, nullptr)); e.go(k, {4096}, {64}); }; e.check = [=, &e] { e.grid(out, pat, "published data seen complete"); e.eq(e.data<uint32_t>(r)[4096], 4096u, "device-wide counter"); };
}});
T.push_back({5, "sequential_atomics", "SEQUENTIALLY CONSISTENT ATOMICS", {"__opencl_c_atomic_order_seq_cst", "__opencl_c_atomic_scope_device"}, {}, [](Env& e) {   // two writers that each look at the other's flag: at least one must see it
    auto f = e.buf(16384), out = e.out(); auto k = e.args(e.kernel("seq_cst"), f, out), j = e.args(e.kernel("seq_cst_check"), out); e.frame = [=, &e](float) { cl_uint z = 0; CL(clEnqueueFillBuffer(e.q, f.m, &z, 4, 0, f.size, 0, nullptr, nullptr)); e.go(k, {4096}, {64}); e.go(j, {2048}); }; e.check = [=, &e] { e.grid(out, pat, "each pair of flags"); };
}});
T.push_back({5, "long_maths", "64-BIT INTEGERS", {"__opencl_c_int64"}, {}, [](Env& e) { simple(e, "int64", [](uint32_t i) { uint64_t a = (i + 1) * 0x9E3779B97F4A7C15ull, q = a / (i * 7 + 3), r = a % (i * 7 + 3); return (uint32_t)(a >> 32) ^ (uint32_t)a ^ (uint32_t)(q >> 20) ^ (uint32_t)r ^ (uint32_t)((int64_t)a >> 40); }, "multiply, divide and shift"); }});
T.push_back({5, "generic_pointers", "GENERIC ADDRESS SPACE", {"__opencl_c_generic_address_space"}, {}, [](Env& e) { auto out = e.out(), g = e.bufv(std::vector<uint32_t>{1, 2, 3, 4, 5, 6, 7, 8}); auto k = e.args(e.kernel("generic"), out, g, Local{256}); e.frame = [=, &e](float) { e.go(k, {4096}, {64}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return 36 + 128 + 6 + i; }, "one function used on global, local and private memory"); }; }});
T.push_back({5, "program_variables", "PROGRAM-SCOPE VARIABLES", {"__opencl_c_program_scope_global_variables"}, {}, [](Env& e) { auto p = e.program("globals"); auto w = e.kernel(p, "w"); auto out = e.out(); auto k = e.args(e.kernel(p), out); e.frame = [=, &e](float) { e.go(w, {64}); e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return (i & 63) * 5 + 1 + i; }, "table kept between kernels"); }; }});
T.push_back({5, "group_functions", "WORK-GROUP FUNCTIONS", {"__opencl_c_work_group_collective_functions"}, {}, [](Env& e) { simple(e, "collectives", pat, "reduce, scan, broadcast, all, any"); }});
T.push_back({5, "pipes", "PIPES", {"pipes"}, {"__opencl_c_pipes"}, [](Env& e) {
    auto pipe = e.own(mk([&](cl_int* r) { return clCreatePipe(e.cl.ctx, 0, 4, 4096, nullptr, r); })); auto p = e.program("pipes"); auto out = e.out(); auto w = e.args(e.kernel(p, "w"), pipe), k = e.args(e.kernel(p), pipe, out); e.frame = [=, &e](float) { e.go(w, {4096}); e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "packets received"); };
}});
T.push_back({5, "device_queue", "KERNELS STARTED BY KERNELS", {"device-queue"}, {"__opencl_c_device_enqueue"}, [](Env& e) { e.queue(CL_QUEUE_OUT_OF_ORDER_EXEC_MODE_ENABLE | CL_QUEUE_ON_DEVICE | CL_QUEUE_ON_DEVICE_DEFAULT); auto out = e.out(); auto k = e.args(e.kernel("device_queue"), out); e.frame = [=, &e](float) { e.go(k, {1}); }; e.check = [=, &e] { e.grid(out, pat, "output of the child kernel"); }; }});
T.push_back({5, "spirv_kernel", "SPIR-V KERNELS", {"spirv"}, {"cl_khr_il_program"}, [](Env& e) { spirv(e, false, 1027); }});
T.push_back({5, "specialization", "SPECIALIZATION CONSTANTS", {"spirv", "cl:2.2"}, {}, [](Env& e) { spirv(e, true, 517); }});
T.push_back({5, "object_properties", "OBJECT PROPERTIES", {"cl:3.0"}, {}, [](Env& e) {
    cl_mem_properties none[] = {0}; Buf b{e.own(mk([&](cl_int* r) { return clCreateBufferWithProperties(e.cl.ctx, none, CL_MEM_READ_WRITE, 16384, nullptr, r); })), 16384}; e.show(b); auto k = e.args(e.kernel("pat"), b, 0u); e.frame = [=, &e](float) { e.go(k, {4096}); };
    e.check = [=, &e] { e.grid(b, pat, "kernel output"); cl_mem_properties got[4] = {9, 9, 9, 9}; size_t n = 0; CL(clGetMemObjectInfo(b.m, CL_MEM_PROPERTIES, sizeof got, got, &n)); e.expect(e.obs(n == sizeof none && got[0] == 0), "the buffer does not report the properties it was created with"); };
}});
T.push_back({5, "svm_free_queued", "FREEING SHARED MEMORY IN A QUEUE", {"svm-coarse"}, {}, [](Env& e) {   // the memory must live until the commands before it have used it
    auto* b = (uint32_t*)svm(e, 16384); struct Count { std::atomic<int> asked{0}, freed{0}; }; auto n = std::make_shared<Count>(); struct Job { std::shared_ptr<Count> n; cl_context c; };
    e.frame = [=, &e](float) {
        void* a = clSVMAlloc(e.cl.ctx, CL_MEM_READ_WRITE, 16384, 0); if (!a) throw std::runtime_error("clSVMAlloc failed"); auto j = std::make_unique<Job>(Job{n, e.cl.ctx}); cl_uint f = 0xff305070; CL(clEnqueueSVMMemFill(e.q, a, &f, 4, 16384, 0, nullptr, nullptr)); CL(clEnqueueSVMMemcpy(e.q, CL_FALSE, b, a, 16384, 0, nullptr, nullptr));
        CL(clEnqueueSVMFree(e.q, 1, &a, [](cl_command_queue, cl_uint k, void* p[], void* u) { std::unique_ptr<Job> x((Job*)u); for (cl_uint i = 0; i < k; i++) clSVMFree(x->c, p[i]); x->n->freed++; }, j.get(), 0, nullptr, nullptr)); (void)j.release(); n->asked++;
    };
    e.check = [=, &e] { for (int t = 0; t < 2000 && n->freed < n->asked; t++) std::this_thread::sleep_for(std::chrono::milliseconds(1)); e.eq(e.obs(n->freed.load()), n->asked.load(), "blocks freed"); withMap(e, b, 16384, [&] { for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs(b[i]), 0xff305070u, "value copied before the memory was freed"); }); };
}});
T.push_back({5, "svm_migrate", "MOVING SHARED MEMORY", {"svm-coarse", "cl:2.1"}, {}, [](Env& e) {
    auto* v = (uint32_t*)svm(e, 16384); auto k = e.kernel("svm_inc"); CL(clSetKernelArgSVMPointer(k, 0, v)); e.frame = [=, &e](float) { cl_uint z = 5; const void* p = v; CL(clEnqueueSVMMemFill(e.q, v, &z, 4, 16384, 0, nullptr, nullptr)); CL(clEnqueueSVMMigrateMem(e.q, 1, &p, nullptr, 0, 0, nullptr, nullptr)); e.go(k, {4096}); CL(clEnqueueSVMMigrateMem(e.q, 1, &p, nullptr, CL_MIGRATE_MEM_OBJECT_HOST, 0, nullptr, nullptr)); };
    e.check = [=, &e] { withMap(e, v, 16384, [&] { for (uint32_t i = 0; i < 4096; i++) e.eq(e.obs(v[i]), 16u, "value"); }); };
}});
}
}
