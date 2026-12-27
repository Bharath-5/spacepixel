# Known driver issues
These tests are left failing on purpose. The program knows them too, from the table in `src/harness/known.cpp`: if you find a new
driver fault, add it there and here.

`solid_rect` fails on lavapipe (Mesa 26.3.3). A solid rectangle whose corner starts at or past the centre
of an RGBA8 target is written as zeros. `LP_PERF=no_rast_linear` makes it pass, which points to
llvmpipe's linear rasterizer.

`dynamic_logic_op` fails on lavapipe (Mesa 26.3.3). A second `vkCmdSetLogicOpEXT` has no effect until some other state changes:
turning the logic operation off and on again, or binding the same pipeline once more, makes it pass.

`shader_clock` sometimes fails on Mesa's Intel Vulkan driver (26.3.3, HD Graphics 530): in 57 of 221 runs. The clock starts again from a small
value while a shader runs, so its second reading is smaller than its first, for example `0x2d124` and then `0x2dac`. `GL_ARB_shader_clock` says that
time increments monotonically and wraps only after 64 bits. The cause is not known, and it is not reported to Mesa yet.

Mesa's OpenCL driver (26.3.3) refuses a buffer made with `CL_MEM_IMMUTABLE_EXT` as a `global const` argument. We found no such rule in the
specification. `immutable_memory` therefore reads it as `constant`, which works.

`profiling` fails on Mesa's OpenCL driver (26.3.3, Intel HD 530). It reports about 0.001 ms for kernels that take
hundreds of milliseconds. GPU times are therefore left out of OpenCL reports there.

`subgroup_ballot` fails on PoCL 7.2 (CPU). The driver reports `cl_khr_subgroup_ballot`, but its kernel library lacks
`sub_group_ballot_bit_count`, `sub_group_inverse_ballot` and `sub_group_ballot_exclusive_scan`.

`suggested_size` fails on PoCL 7.2 (CPU). `clGetKernelSuggestedLocalWorkSizeKHR` always writes three values, even for a
one-dimensional range, and so overwrites the caller's memory. The test gives it spare room and checks it.

`memory_budget` fails on the 32-bit Windows build of lavapipe (Mesa 26.3.3): the reported budget is larger than the heap,
which the Vulkan specification does not allow. The 64-bit build is fine.

Two Vulkan tests fail on NVIDIA (RTX 3050 Laptop GPU, drivers 610.91 and 621.47, Windows). Both pass on Intel and lavapipe
without validation errors. We found no rule of the specification that the tests break, but NVIDIA has not confirmed either
fault. `repro/vk_float_controls2.cpp` and `repro/vk_sliced_3d_view.cpp` are small stand-alone programs for them:

- `float_controls2`: `(x + 2^24) - 2^24` returns `x`, although both operations are decorated with `FPFastMathMode None`,
  which forbids simplifying it. It also happens if 2^24 comes from a buffer. With the execution mode `FPFastMathDefault None`
  instead of the decorations, the results are correct.
- `sliced_3d_view`: pixels written through a sliced view of a 3D image land in the wrong place, and partly in slices
  outside the view. In an image with 4 slices, views of 1 or 2 slices are wrong and views of 3 or 4 are correct. All the
  numbers fit a driver that takes the block depth from `sliceCount` instead of from the depth of the image.

Four Vulkan tests fail on Intel UHD Graphics with Windows (driver 31.0.101.4502), the same way in each of several runs. All pass on NVIDIA, on
Mesa's Intel driver and on lavapipe, the last two without validation errors. We have not tried a newer driver or reported them yet:

- `subgroup_size`: with a required subgroup size, the sizes are right, but the constant `0xff000000` that the shader adds is missing.
- `dynamic_depth_clamp`: after `vkCmdSetDepthClampEnableEXT` turns clamping off, geometry beyond the far plane is still drawn.
- `dynamic_depth_range`: `vkCmdSetDepthClipNegativeOneToOneEXT` has no effect. The same setting in the pipeline works.
- `ycbcr_444`: the driver crashes (in `igvk64.dll`), although it reports the format as usable. Use `--skip ycbcr_444` for a full run.

`stream_output` fails there with Direct3D 12 in every run: of three captured vertices, the positions are right, but the colours are lost. In one run
part of them survived. The same shader and layout work with Direct3D 11 on that GPU, and with Direct3D 12 on NVIDIA, WARP and vkd3d-proton.

`tile_copies` loses the device there with Direct3D 11 in every run (five so far). In the four where the program printed the reason, it was
`DXGI_ERROR_DRIVER_INTERNAL_ERROR`. In two of them the device was already gone before the test copied any tile: until then it had only mapped
tiles of a buffer, with one `UpdateTileMappings` call for two regions and one `CopyTileMappings` call. We have not found out which of the two is
to blame. `tiled_resources`, which maps one region per call and never uses `CopyTileMappings`, passes. NVIDIA and WARP pass both tests. The program
makes a new device afterwards, and the tests that follow are not affected.

`svm_free_queued` crashes there with OpenCL (in `igdrcl64.dll`): in all 16 runs on its own, but in only some of the complete checks. The test frees shared
memory with `clEnqueueSVMFree` and a callback that calls `clSVMFree`. It passes on NVIDIA. The cause is not known, and it is not reported yet.

Direct3D 11 stability runs on the same NVIDIA GPU use more and more memory: private memory grew from 691 to 1515 MB in 15
minutes, with no sign of levelling off and no wrong results. The program's own data stayed at 10 MB or less, so the memory is
held outside it. On the Intel GPU of the same laptop, the same program stayed flat (777 to 808 MB in 10 minutes and more
`memory` jobs), which points to the NVIDIA driver. The same kind of run with Vulkan stays flat.

`repro/d3d11_memory_growth.cpp` shows it without SpacePixel. The growth needs
copies between two GPU buffers: 0.3 KB per round for one 16 MB `CopySubresourceRegion`, 2.8 KB for 64 pieces, 5.5 KB for 256.
Clearing or reading back alone does not grow, but all three together cost 16 KB per round. New or reused staging buffers and
the number of threads make no real difference. The memory returns after the device is closed. Driver 621.47 behaves the
same (3.0 KB for 64 pieces, 3.5 KB for 256, 12 to 17 KB for all three). On the laptop's Intel UHD GPU (31.0.101.4502) every phase stays flat. One of two
runs there stopped with `DXGI_ERROR_DEVICE_REMOVED`; the reason is not known, and the program now prints it.

`CopyStructureCount` writes nothing on Windows if the destination is a structured buffer, although Microsoft's
documentation does not forbid it. WARP and NVIDIA (RTX 3050, 610.91) behave the same, so this is Direct3D itself and not a
driver fault. The tests copy to an ordinary buffer.

Direct3D 11 on Linux, with Wine 11.23 and Mesa 26.3.3 on Intel HD 530. All of these are faults of the translation layers:

| Test | Fails on | Reason |
|---|---|---|
| `viewport_scissor` | DXVK 3.2.1 | If the scissor starts left of or above the viewport, DXVK moves that edge but keeps the size, so too much is drawn |
| `predication` | both | Not implemented; both log this |
| `stream_output_vs` | both | Triangles captured from a vertex shader, without a geometry shader, are lost |
| `stream_output` | Wine | `DrawAuto` is not implemented. The capture itself is correct |
| `timestamps` | Wine | The time of compute work is not measured |
| `resource_min_lod` | both | `SetResourceMinLOD` has no effect |

Direct3D 12 on the same computer, with vkd3d-proton 3.2 and with Wine's own implementation:

| Test | Fails on | Reason |
|---|---|---|
| `viewport_scissor` | vkd3d-proton | The same picture as with DXVK above |
| `predication` | vkd3d-proton | Draws are left out although the value allows them |
| `indirect_constants` | both | Root constants from an indirect buffer have no effect; vkd3d-proton needs a Vulkan extension this GPU cannot fully support |
| `bundles`, `immediate_writes`, `render_passes`, `cached_pipeline` | Wine | No effect, or reported as not implemented |

New Direct3D 12 memory is not always zero: on WARP, a program can get back pieces it used before. Microsoft only says "almost always", so this is
not a fault, and the tests write zeros themselves.

Faults of WARP, Microsoft's software renderer, found on GitHub's machines:

| Test | Fails on | Reason |
|---|---|---|
| `wave_lanes`, `wave_arithmetic`, `wave_prefix` | Windows Server 2022 | The device is lost |
| `int64` | Windows Server 2022 | Wrong results |
| `barycentrics_clipped` | all: Windows Server 2022 and 2025, Windows 11 | The weights are wrong if a triangle reaches far beyond the picture; they do not even add up to 1 |
| `atomic64_buffer` | Windows Server 2025, 32-bit program only | The device is lost |

Without a suitable GPU, vkd3d-proton runs the ray tracing tests and most of sector 7 on Mesa's CPU driver, if it is told to:
```
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json VKD3D_CONFIG=dxr VKD3D_SHADER_MODEL=6_6 tools/wine.sh dxvk build-win/spacepixel.exe --api d3d12 --sector 8
```
The tests of mesh shaders and barycentrics do not run in any of these ways, only on WARP so far.
