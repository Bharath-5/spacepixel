//@ pat
kernel void k(global uint* o, uint t) { uint i = get_global_id(0); o[i] = pat(i, t); }
//@ xor
kernel void k(global uint* o, uint a) { uint i = get_global_id(0); o[i] ^= a; }
//@ copy_constant
kernel void k(global uint* o, constant uint* a) { uint i = get_global_id(0); o[i] = a[i]; }
//@ copy
kernel void k(global uint* o, global const uint* a) { uint i = get_global_id(0); o[i] = a[i]; }
//@ args
typedef struct { uint a; float b; uchar4 c; } S;
kernel void k(global uint* o, S s, float4 v, constant uint* table, local uint* tmp, ulong big) {
    uint i = get_global_id(0), l = get_local_id(0); tmp[l] = table[l & 7]; barrier(CLK_LOCAL_MEM_FENCE);
    uint ok = s.a == 7 && s.b == 1.5f && all(s.c == (uchar4)(1, 2, 3, 4)) && all(v == (float4)(1, 2, 3, 4)) && big == 0x123456789abcdefUL;
    o[i] = ok ? pat(i, 0) ^ tmp[63 - l] : 0;
}
//@ options
#ifndef MODE
#error MODE is missing
#endif
kernel void k(global uint* o) { uint i = get_global_id(0); o[i] = pat(i, 0) + MODE * VALUE; }
//@ broken
kernel void k(global uint* o) { o[0] = this_is_not_defined; }
//@ link_main NO_PRELUDE
// NO_PRELUDE
#include "shared.clh"
kernel void k(global uint* o) { uint i = get_global_id(0); o[i] = twist(i) + BIAS; }
//@ link_lib NO_PRELUDE
// NO_PRELUDE
uint twist(uint x) { return x * 3 + 1; }
//@ link_header NO_PRELUDE
// NO_PRELUDE
#define BIAS 7
uint twist(uint);
