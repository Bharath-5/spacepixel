//@ svm_struct
typedef struct { global const uint* p; uint add; } S;
kernel void k(global const S* s, global uint* o) { uint i = get_global_id(0); o[i] = s->p[i] + s->add; }
//@ svm_inc
kernel void k(global uint* p) { uint i = get_global_id(0); p[i] = p[i] * 3 + 1; }
//@ c11_local
kernel void k(global uint* o, local atomic_uint* t) { uint i = get_global_id(0); if (get_local_id(0) == 0) atomic_store_explicit(t, 0u, memory_order_relaxed, memory_scope_work_group); work_group_barrier(CLK_LOCAL_MEM_FENCE); atomic_fetch_add_explicit(t, get_local_id(0) + 1, memory_order_relaxed, memory_scope_work_group); work_group_barrier(CLK_LOCAL_MEM_FENCE); o[i] = atomic_load_explicit(t, memory_order_relaxed, memory_scope_work_group) + i; }
//@ c11_device
kernel void k(global uint* data, global atomic_uint* ready, global uint* o) { uint i = get_global_id(0); data[i] = pat(i, 0); atomic_store_explicit(&ready[i], 1u, memory_order_release, memory_scope_device); uint j = i ^ 64; bool seen = atomic_load_explicit(&ready[j], memory_order_acquire, memory_scope_device) == 1u; o[i] = !seen || data[j] == pat(j, 0) ? pat(i, 0) : 0; atomic_fetch_add_explicit(&ready[4096], 1u, memory_order_acq_rel, memory_scope_device); }
//@ seq_cst
kernel void k(global atomic_uint* f, global uint* o) { uint i = get_global_id(0); atomic_store_explicit(&f[i], 1u, memory_order_seq_cst, memory_scope_device); o[i] = atomic_load_explicit(&f[i ^ 1], memory_order_seq_cst, memory_scope_device); }
//@ seq_cst_check
kernel void k(global uint* o) { uint i = get_global_id(0) * 2; bool ok = o[i] <= 1 && o[i + 1] <= 1 && o[i] + o[i + 1] > 0; o[i] = ok ? pat(i, 0) : 0; o[i + 1] = ok ? pat(i + 1, 0) : 0; }
//@ int64
kernel void k(global uint* o) { uint i = get_global_id(0); ulong a = (i + 1) * 0x9E3779B97F4A7C15UL, n = i * 7 + 3; o[i] = (uint)(a >> 32) ^ (uint)a ^ (uint)((a / n) >> 20) ^ (uint)(a % n) ^ (uint)((long)a >> 40); }
//@ generic
uint total(const uint* p, uint n) { uint s = 0; for (uint i = 0; i < n; i++) s += p[i]; return s; }
kernel void k(global uint* o, global const uint* g, local uint* l) { uint i = get_global_id(0), lid = get_local_id(0); l[lid] = 2; barrier(CLK_LOCAL_MEM_FENCE); uint p[4] = {i, 1, 2, 3}; o[i] = total(g, 8) + total(l, 64) + total(p, 4); }
//@ globals
global uint table[64];
kernel void w() { uint i = get_global_id(0); table[i] = i * 5 + 1; }
kernel void k(global uint* o) { uint i = get_global_id(0); o[i] = table[i & 63] + i; }
//@ collectives
kernel void k(global uint* o) { uint i = get_global_id(0), l = get_local_id(0); uint s = work_group_reduce_add(l), x = work_group_scan_exclusive_add(1u), b = work_group_broadcast(i, 5), a = work_group_all(l < 64) && !work_group_any(l > 63); o[i] = s == 2016 && x == l && b == i - l + 5 && a ? pat(i, 0) : 0; }
//@ pipes
kernel void w(write_only pipe uint p) { uint v = pat(get_global_id(0), 0); write_pipe(p, &v); }
kernel void k(read_only pipe uint p, global uint* o) { uint v; if (read_pipe(p, &v) == 0) o[(v & 255) / 4 + (v >> 8 & 255) / 4 * 64] = v; }
//@ device_queue
kernel void k(global uint* o) { enqueue_kernel(get_default_queue(), CLK_ENQUEUE_FLAGS_WAIT_KERNEL, ndrange_1D(4096), ^{ uint i = get_global_id(0); o[i] = pat(i, 0); }); }
