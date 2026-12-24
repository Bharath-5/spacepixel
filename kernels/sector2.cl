//@ img_write
kernel void k(write_only image2d_t im, uint t) { int2 p = (int2)(get_global_id(0), get_global_id(1)); uint v = pat(p.y * 64 + p.x, t); write_imagef(im, p, convert_float4((uint4)(v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24)) / 255.0f); }
//@ img_sample
kernel void k(global uint* o, read_only image2d_t im, sampler_t clamped, sampler_t repeated) { uint i = get_global_id(0), x = i & 63, y = i >> 6; float u = (x + .5f) / 64; o[i] = pack(y < 32 ? read_imagef(im, clamped, (float2)(u, .5f)) : read_imagef(im, repeated, (float2)(u * 2, .5f))); }
//@ img_1d
kernel void k(global uint* o, read_only image1d_t im) { int i = get_global_id(0); o[i] = read_imageui(im, i).x; }
//@ img_1d_buffer
kernel void k(global uint* o, read_only image1d_buffer_t im) { int i = get_global_id(0); o[i] = read_imageui(im, i).x; }
//@ img_3d
kernel void k(global uint* o, read_only image3d_t im) { int i = get_global_id(0); const sampler_t s = CLK_NORMALIZED_COORDS_FALSE | CLK_ADDRESS_NONE | CLK_FILTER_NEAREST; o[i] = read_imageui(im, s, (int4)(i & 15, i >> 4 & 15, i >> 8, 0)).x; }
//@ img_3d_write
#pragma OPENCL EXTENSION cl_khr_3d_image_writes : enable
kernel void k(write_only image3d_t im) { int4 p = (int4)(get_global_id(0), get_global_id(1), get_global_id(2), 0); write_imageui(im, p, (uint4)(pat(p.z * 256 + p.y * 16 + p.x, 0), 0, 0, 0)); }
//@ img_array
kernel void k(global uint* o, read_only image2d_array_t im) { int i = get_global_id(0); const sampler_t s = CLK_NORMALIZED_COORDS_FALSE | CLK_ADDRESS_NONE | CLK_FILTER_NEAREST; o[i] = get_image_array_size(im) == 8 ? read_imageui(im, s, (int4)(i & 63, i >> 6 & 7, i >> 9, 0)).x : 0; }
//@ img_format_write
kernel void k(write_only image2d_t im) { write_imagef(im, (int2)(get_global_id(0), get_global_id(1)), (float4)(.25f, .5f, .75f, 1)); }
//@ img_format_read
kernel void k(global float4* o, read_only image2d_t im) { const sampler_t s = CLK_NORMALIZED_COORDS_FALSE | CLK_ADDRESS_NONE | CLK_FILTER_NEAREST; int i = get_global_id(0); o[i] = read_imagef(im, s, (int2)(i & 7, i >> 3)); }
//@ img_rw
kernel void k(read_write image2d_t im) { int2 p = (int2)(get_global_id(0), get_global_id(1)); write_imagef(im, p, read_imagef(im, p).zyxw); }
//@ img_depth
#pragma OPENCL EXTENSION cl_khr_depth_images : enable
kernel void k(global uint* o, read_only image2d_depth_t im) { const sampler_t s = CLK_NORMALIZED_COORDS_FALSE | CLK_ADDRESS_NONE | CLK_FILTER_NEAREST; int i = get_global_id(0); o[i] = (uint)(read_imagef(im, s, (int2)(i & 63, i >> 6)) * 4096 + .5f); }
