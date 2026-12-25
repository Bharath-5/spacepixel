//@ bn_small
kernel void k(global uint* o, uint n) { o[get_global_id(0)] = n; }
//@ bn_build
kernel void k(global uint* o) { uint i = get_global_id(0); float s = 0; for (uint r = 0; r < 12; r++) s += sin((float)(i + r + K % 97u)) * cos((float)(i * 3 + r + K % 89u)); o[i] = s > 1e6f ? 0 : K; }
