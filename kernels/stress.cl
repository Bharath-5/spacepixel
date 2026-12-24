//@ st_hash
kernel void k(global uint* o, uint seed, uint rounds) { uint i = get_global_id(0), x = i * 2654435761u ^ seed; for (uint r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } o[i] = x; }
//@ st_fill
kernel void k(global uint* o, uint m, uint x) { uint i = get_global_id(0); o[i] = (i * m) ^ x; }
//@ st_step
kernel void k(global uint* o, uint m, uint a) { uint i = get_global_id(0); o[i] = o[i] * m + a; }
//@ st_atomic
kernel void k(global volatile uint* o) { atomic_inc(&o[get_global_id(0) & 15]); }
