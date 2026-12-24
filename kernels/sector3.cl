//@ ids
kernel void k(global uint* o) { uint x = get_global_id(0), y = get_global_id(1); uint ok = get_group_id(0) == x / 8 && get_group_id(1) == y / 16 && get_local_id(0) == x % 8 && get_local_id(1) == y % 16 && get_num_groups(0) == 8 && get_num_groups(1) == 4 && get_local_size(1) == 16 && get_work_dim() == 2; o[y * 64 + x] = ok ? pat(y * 64 + x, 0) : 0; }
//@ local_mem
kernel void k(global uint* o, local uint* t) { uint i = get_global_id(0), l = get_local_id(0); t[l] = i; barrier(CLK_LOCAL_MEM_FENCE); uint s = 0; for (uint j = 0; j < 64; j++) s += t[j]; o[i] = t[63 - l] + (s << 12); }
//@ offset
kernel void k(global uint* o) { uint x = get_global_id(0), y = get_global_id(1); o[y * 64 + x] = get_global_offset(0) == 16 && get_global_offset(1) == 8 ? pat(y * 64 + x, 0) : 1; }
//@ vectors
kernel void k(global uint* o) { uint i = get_global_id(0); uchar4 a = (uchar4)(i, i >> 8, 3, 4), b = a.wzyx; uint8 v = (uint8)(0, 1, 2, 3, 4, 5, 6, 7) + i; uint4 s = shuffle2(v.lo, v.hi, (uint4)(7, 0, 5, 2)); o[i] = as_uint(b) ^ (s.x + s.y * 3 + s.z * 5 + s.w * 7) ^ dot(convert_float4(v.lo), (float4)(0, 0, 0, 1)) > 0 ? as_uint(b) ^ (s.x + s.y * 3 + s.z * 5 + s.w * 7) : 0; }
//@ integers
kernel void k(global uint* o) { uint i = get_global_id(0), x = i * 2654435761u; o[i] = popcount(x) + clz(i) * 64 + (rotate(x, 7u) ^ mul_hi(x, x)) + add_sat(0xfffff800u, i) + abs_diff(i, 2000u) + hadd(i, 4095u) + (uint)mad24((int)i, 3, 5) + (uint)upsample((ushort)i, (ushort)7); }
//@ small_types
kernel void k(global uint* o, global uchar* c, global ushort* s) { uint i = get_global_id(0); c[i] = i * 3; s[i] = i * 7; char n = (char)(i * 3); o[i] = (uint)c[i] | (uint)s[i] << 8 | (n < 0 ? 1u << 24 : 0); }
//@ maths
kernel void k(global float* o, global const float* x) { uint i = get_global_id(0), n = get_global_size(0); float v = x[i]; o[i] = sin(v); o[n + i] = cos(v); o[2 * n + i] = exp(v * .1f); o[3 * n + i] = log(v); o[4 * n + i] = pow(v, 1.7f); o[5 * n + i] = sqrt(v); o[6 * n + i] = atan2(v, 3.0f); o[7 * n + i] = tan(v); }
//@ rounding
kernel void k(global uint* o) { uint i = get_global_id(0); float f = (float)i * .5f - 1000; int a = (int)floor(f) + 3 * (int)ceil(f) + 5 * (int)trunc(f) + 7 * (int)rint(f) + 11 * (int)fmin(f, 12.0f) + 13 * (int)clamp(f, -5.0f, 5.0f) + 17 * (int)fma(f, 2.0f, 1.0f) + 19 * convert_int_rtp(f); o[i] = (uint)a; }
//@ atomics
kernel void k(global volatile int* c) { int i = get_global_id(0); atomic_add(&c[0], i); atomic_min(&c[1], i - 77); atomic_max(&c[2], i); atomic_inc(&c[3]); atomic_xor(&c[4], i); atomic_or(&c[5], i); atomic_sub(&c[7], 3); if (i % 64) return; int old = c[6]; for (;;) { int seen = atomic_cmpxchg(&c[6], old, old + 2); if (seen == old) break; old = seen; } }
//@ atomics_local
kernel void k(global uint* o, local uint* t) { uint i = get_global_id(0); if (get_local_id(0) == 0) t[0] = 0; barrier(CLK_LOCAL_MEM_FENCE); atomic_add(t, get_local_id(0)); barrier(CLK_LOCAL_MEM_FENCE); o[i] = t[0] + i; }
//@ atomics64
#pragma OPENCL EXTENSION cl_khr_int64_base_atomics : enable
#pragma OPENCL EXTENSION cl_khr_int64_extended_atomics : enable
kernel void k(global volatile ulong* c) { ulong i = get_global_id(0); atom_add(&c[0], (1UL << 33) + 1); atom_max(&c[1], i << 40); }
//@ half_convert
kernel void k(global uint* o, global half* h) { uint i = get_global_id(0); global ushort* b = (global ushort*)h; b[i] = 0x3c00 + i; mem_fence(CLK_GLOBAL_MEM_FENCE); float f = vload_half(i, h); vstore_half(f * 2, i, h); mem_fence(CLK_GLOBAL_MEM_FENCE); o[i] = b[i]; }
//@ fp16
#pragma OPENCL EXTENSION cl_khr_fp16 : enable
kernel void k(global uint* o) { uint i = get_global_id(0); half h = (half)(i & 1023), z = h * 0.5h + 0.25h; o[i] = (uint)(z * 4.0h) + (sizeof(z) << 16); }
//@ fp64
#pragma OPENCL EXTENSION cl_khr_fp64 : enable
kernel void k(global uint* o) { uint i = get_global_id(0); double b = 1073741824.0, d = b + i * 0.25; o[i] = (uint)((d - b) * 4.0); }
//@ nonuniform
kernel void k(global uint* o) { uint i = get_global_id(0); o[i] = get_local_size(0) == (i >= 4000 ? 96 : 100) && get_enqueued_local_size(0) == 100 ? pat(i, 0) : 0; }
