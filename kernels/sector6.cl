//@ sg_basic
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(); uint f = sub_group_broadcast(i, 0); o[i] = sub_group_reduce_add(1u) == n && sub_group_scan_exclusive_add(1u) == l && l < n && sub_group_all(f == sub_group_reduce_min(f)) ? pat(i, 0) : 0; }
//@ sg_ballot
#pragma OPENCL EXTENSION cl_khr_subgroup_ballot : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(); uint4 a = sub_group_ballot(1), b = sub_group_ballot(l & 1); o[i] = sub_group_ballot_bit_count(a) == n && sub_group_ballot_bit_count(b) == n / 2 && sub_group_inverse_ballot(b) == (int)(l & 1) && sub_group_ballot_exclusive_scan(a) == l ? pat(i, 0) : 0; }
//@ sg_shuffle
#pragma OPENCL EXTENSION cl_khr_subgroup_shuffle : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(); uint v = l * 7 + 1; o[i] = sub_group_shuffle(v, n - 1 - l) == (n - 1 - l) * 7 + 1 && sub_group_shuffle_xor(v, 1u) == (l ^ 1) * 7 + 1 ? pat(i, 0) : 0; }
//@ sg_relative
#pragma OPENCL EXTENSION cl_khr_subgroup_shuffle_relative : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(); uint u = sub_group_shuffle_up(l, 1u), d = sub_group_shuffle_down(l, 1u); o[i] = (l == 0 || u == l - 1) && (l == n - 1 || d == l + 1) ? pat(i, 0) : 0; }
//@ sg_non_uniform
#pragma OPENCL EXTENSION cl_khr_subgroup_non_uniform_arithmetic : enable
#pragma OPENCL EXTENSION cl_khr_subgroup_non_uniform_vote : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(), ok; if (l & 1) ok = sub_group_non_uniform_reduce_add(1u) == n / 2 && sub_group_non_uniform_all(l & 1); else ok = sub_group_non_uniform_reduce_max(l) == n - 2 && !sub_group_non_uniform_any(l & 1); o[i] = ok ? pat(i, 0) : 0; }
//@ sg_clustered
#pragma OPENCL EXTENSION cl_khr_subgroup_clustered_reduce : enable
kernel void k(global uint* o) { uint i = get_global_id(0), l = get_sub_group_local_id(); o[i] = sub_group_clustered_reduce_add(l, 4) == (l & ~3u) * 4 + 6 ? pat(i, 0) : 0; }
//@ sg_rotate
#pragma OPENCL EXTENSION cl_khr_subgroup_rotate : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(), l = get_sub_group_local_id(); o[i] = sub_group_rotate(l, 3) == (l + 3) % n ? pat(i, 0) : 0; }
//@ sg_types
#pragma OPENCL EXTENSION cl_khr_subgroup_extended_types : enable
kernel void k(global uint* o) { uint i = get_global_id(0), n = get_sub_group_size(); uchar a = sub_group_reduce_max((uchar)get_sub_group_local_id()); ushort4 b = sub_group_broadcast((ushort4)(get_sub_group_local_id(), 1, 2, 3), 1); o[i] = a == n - 1 && b.x == 1 && b.w == 3 ? pat(i, 0) : 0; }
//@ sg_intel
#pragma OPENCL EXTENSION cl_intel_subgroups : enable
#pragma OPENCL EXTENSION cl_intel_required_subgroup_size : enable
__attribute__((intel_reqd_sub_group_size(SIZE))) kernel void k(global uint* o) { uint i = get_global_id(0), l = get_sub_group_local_id(); o[i] = get_sub_group_size() == SIZE && intel_sub_group_shuffle(l * 3, SIZE - 1 - l) == (SIZE - 1 - l) * 3 ? pat(i, 0) : 0; }
//@ dot
#pragma OPENCL EXTENSION cl_khr_integer_dot_product : enable
kernel void k(global uint* o) { uint i = get_global_id(0), a = i * 2654435761u, b = i * 40503u + 77u; o[i] = dot_4x8packed_uu_uint(a, b) + (uint)dot_4x8packed_ss_int(a, b) * 7u + (dot_acc_sat_4x8packed_uu_uint(a, b, 0xffffffffu) == 0xffffffffu ? 1u : 0u); }
//@ bits
#pragma OPENCL EXTENSION cl_khr_extended_bit_ops : enable
kernel void k(global uint* o) { uint i = get_global_id(0); o[i] = bit_reverse(i) ^ bitfield_insert(0u, i, 4, 8) ^ bitfield_extract_unsigned(i * 2654435761u, 5, 11) ^ (uint)bitfield_extract_signed(i, 0, 4); }
//@ expect
#pragma OPENCL EXTENSION cl_khr_expect_assume : enable
kernel void k(global uint* o) { uint i = get_global_id(0); __builtin_assume(i < 4096); o[i] = __builtin_expect(i & 1, 1) ? pat(i, 0) : pat(i, 0) ^ 255; }
//@ clock
#pragma OPENCL EXTENSION cl_khr_kernel_clock : enable
kernel void k(global uint* o) { uint i = get_global_id(0); ulong a = clock_read_device(); uint x = i; for (int j = 0; j < 200; j++) x = x * 1664525u + 1; ulong b = clock_read_device(); o[i] = a != 0 && b >= a && x != 1 ? pat(i, 0) : 0; }
//@ clock_scopes
#pragma OPENCL EXTENSION cl_khr_kernel_clock : enable
kernel void k(global uint* o) { uint i = get_global_id(0); ulong a = clock_read_work_group(), c = clock_read_sub_group(); uint x = i; for (int j = 0; j < 200; j++) x = x * 1664525u + 1; ulong b = clock_read_work_group(), d = clock_read_sub_group(); o[i] = a != 0 && c != 0 && b >= a && d >= c && x != 1 ? pat(i, 0) : 0; }
//@ fp32_local
#pragma OPENCL EXTENSION cl_ext_float_atomics : enable
kernel void k(global uint* o, local atomic_float* c) { uint l = get_local_id(0); if (!l) { atomic_init(&c[0], 0.0f); atomic_init(&c[1], -1e9f); atomic_init(&c[2], 1e9f); } barrier(CLK_LOCAL_MEM_FENCE); float v = (float)(l * 37 % 64) - 10; atomic_fetch_add_explicit(&c[0], l * .5f, memory_order_relaxed, memory_scope_work_group); atomic_fetch_max_explicit(&c[1], v, memory_order_relaxed, memory_scope_work_group); atomic_fetch_min_explicit(&c[2], v, memory_order_relaxed, memory_scope_work_group); barrier(CLK_LOCAL_MEM_FENCE); float s = atomic_load_explicit(&c[0], memory_order_relaxed, memory_scope_work_group), hi = atomic_load_explicit(&c[1], memory_order_relaxed, memory_scope_work_group), lo = atomic_load_explicit(&c[2], memory_order_relaxed, memory_scope_work_group); o[get_global_id(0)] = (uint)get_global_id(0) * 65536u + (uint)s + (uint)hi * 4 + (uint)-lo; }
//@ fp32_add
#pragma OPENCL EXTENSION cl_ext_float_atomics : enable
kernel void k(global atomic_float* c) { atomic_fetch_add_explicit(&c[get_group_id(0)], get_local_id(0) * .5f, memory_order_relaxed, memory_scope_work_group); }
//@ fp64_atomics
#pragma OPENCL EXTENSION cl_khr_fp64 : enable
#pragma OPENCL EXTENSION cl_khr_int64_base_atomics : enable
#pragma OPENCL EXTENSION cl_khr_int64_extended_atomics : enable
#pragma OPENCL EXTENSION cl_ext_float_atomics : enable
#define ALL memory_order_relaxed, memory_scope_work_group
kernel void k(global atomic_double* c, global uint* o, local atomic_double* t) { uint l = get_local_id(0), g = get_group_id(0) * 3; double v = 1099511627776.0 + l; if (!l) for (int j = 0; j < 3; j++) atomic_init(&t[j], 0.0); barrier(CLK_LOCAL_MEM_FENCE);
  atomic_fetch_add_explicit(&c[g], v, ALL); atomic_fetch_max_explicit(&c[g + 1], v, ALL); atomic_fetch_min_explicit(&c[g + 2], -v, ALL); atomic_fetch_add_explicit(&t[0], v, ALL); atomic_fetch_max_explicit(&t[1], v, ALL); atomic_fetch_min_explicit(&t[2], -v, ALL); barrier(CLK_LOCAL_MEM_FENCE);
  bool ok = atomic_load_explicit(&t[0], ALL) == 64 * 1099511627776.0 + 2016 && atomic_load_explicit(&t[1], ALL) == 1099511627776.0 + 63 && atomic_load_explicit(&t[2], ALL) == -1099511627776.0 - 63; o[get_global_id(0)] = ok ? pat(get_global_id(0), 0) : 0; }
//@ float_atomics
#pragma OPENCL EXTENSION cl_ext_float_atomics : enable
// Each work-group has its own pair: the scope that every device supports covers one work-group only.
kernel void k(global atomic_float* c) { uint g = get_group_id(0) * 2; float v = (float)(get_global_id(0) * 37 % 4096) - 100; atomic_fetch_min_explicit(&c[g], v, memory_order_relaxed, memory_scope_work_group); atomic_fetch_max_explicit(&c[g + 1], v, memory_order_relaxed, memory_scope_work_group); }
