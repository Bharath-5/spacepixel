# All options and modes
The short version is in the [README](../README.md).

## Quick start
Double-click the program, or start it without options. A window opens in which you choose what to do,
the API, the GPU, the tests and everything else, and which shows the results:

![The window](images/gui.png)

**Check my drivers** is the quickest way to find out whether your drivers are in order. It runs every test and a short stress run on
every API and GPU of the computer, takes one to two minutes per GPU, and ends in one verdict and one report:

| Verdict | Meaning |
|---|---|
| No problems found | Everything that this driver supports gave correct results |
| Only known problems | The only failures are [known faults](#results) of these drivers |
| New problems found | A wrong result, crash or hang that is not on the list of known faults |

If a driver crashes or hangs in a test, the check goes on with the tests after it. Software renderers are left out, and an API without a driver is listed but does not count as a problem. The stress runs open a window for a
few seconds each. The check is short: for faults that need time, heat or real play, use the other modes.

- Point at a setting to see what it does. Settings that make no sense for the current choice are greyed out.
- Each run is a separate process. If the driver crashes or hangs, the window survives and tells you.
- **Stop** ends a run and writes the report. **Stop at once**, on the second click, is for a driver that hangs.
- The window is drawn by the CPU, so it does not depend on the driver being tested.
- The line above **Start** is the same run as a command, to copy into a terminal or a script.

The command line does the same without the window:
```
spacepixel --quick           # check every driver of this computer
spacepixel --play            # play
spacepixel --demo            # it plays itself, prints a summary and exits
spacepixel --stability 5     # stress the GPU for 5 minutes
spacepixel --api opencl      # the same game, testing OpenCL (works with the options above)
spacepixel --api d3d11       # the same game, drawn with and testing Direct3D 11 (Windows)
spacepixel --api d3d12       # the same for Direct3D 12
```
On Linux the program is `./build/spacepixel`. With Visual Studio it is `build\Release\spacepixel.exe`.

You need a GPU and driver with Vulkan 1.3 or newer. [OpenCL](#opencl) needs an OpenCL driver as well.
[Direct3D 11](#direct3d-11) needs no Vulkan.

## Playing
| Key | Action |
|---|---|
| Arrow keys or WASD | Move |
| Space | Fire |
| Esc | Quit and write the report |

The glowing cores show the output of the feature being tested. The bar at the top shows progress: green passed, red
failed, amber skipped, dark still to come. Losing your ship costs score, but never skips a test.

| | |
|---|---|
| ![Warp tunnel](images/warp.gif) | ![Mothership](images/mothership.png) |
| 3D warp tunnel between sectors | The 3D mothership in sector 6 |
| ![Boss](images/boss.png) | ![Stability mode](images/stability.png) |
| Boss fight | Stability mode |

(The FPS shown in some of these pictures is low because every frame was being saved to disk.)

## Sectors
These are the Vulkan sectors. The OpenCL ones are [listed below](#opencl).

| Sector | What it tests | Tests |
|---|---|---|
| 1 Launch Bay | Memory, buffers, copies, synchronization, descriptors | 13 |
| 2 Asteroid Belt | Drawing, blending, depth, textures, multisampling | 31 |
| 3 Nebula | Compute, tessellation, geometry shaders, queries, sparse memory | 19 |
| 4 Warp Gate | Vulkan 1.1 and 1.2 | 25 |
| 5 Ion Storm | Vulkan 1.3 and 1.4 | 26 |
| 6 Mothership | Ray tracing, mesh shaders, dynamic state, other extensions, presentation | 34 |
| 7 Event Horizon | Robustness, descriptor heaps, present timing, variable pointers | 14 |
| 8 Deep Field | 3D scenes: meshes and depth, perspective, shadow mapping, skybox | 4 |
| 9 Dry Dock | Separate compute and transfer queues, and the less common parts of core Vulkan | 33 |
| 10 Nova Core | All ray tracing stages, cooperative matrices, new number formats, generated commands | 17 |
| 11 Outer Rim | Recent extensions: device address commands, pipeline binaries, feedback loops, HDR, more dynamic state | 68 |
| 12 Xenotech | Vendor extensions: AMD, NVIDIA, Intel, Mesa, Arm | 21 |

No GPU supports everything, so some tests are always skipped. If you have more than one GPU, a dedicated one is chosen
first; use `--device` to pick another.

## OpenCL
`--api opencl` plays the same game, but the cores show OpenCL kernels. Vulkan still draws the game, because OpenCL
cannot draw.

| Sector | What it tests | Tests |
|---|---|---|
| 1 Launch Bay | Buffers, mapping, kernel arguments, building, linking and saving programs, object lifetimes | 18 |
| 2 Asteroid Belt | Images of every shape, samplers, formats, copies | 14 |
| 3 Nebula | Work-groups, local memory, vectors, maths accuracy, atomics, half and double precision | 15 |
| 4 Warp Gate | Events, callbacks, out-of-order queues, profiling, native kernels, sub-devices | 10 |
| 5 Ion Storm | Shared virtual memory, C11 atomics, pipes, device-side queues, SPIR-V, specialization constants | 18 |
| 6 Mothership | Subgroups, command buffers, semaphores, dot products and other extensions | 26 |

A GPU is chosen before a CPU. `--device` takes part of a device's name, its number, or `cpu`; `--list` shows what your
device supports. Install the driver for your device:

| Device | Driver |
|---|---|
| NVIDIA, or AMD and Intel on Windows | Usually included in the normal graphics driver |
| AMD, Intel or NVIDIA on Linux with Mesa | `opencl-mesa` on Arch, `mesa-opencl-icd` on Ubuntu. Set `RUSTICL_ENABLE`, see below |
| Any CPU | [PoCL](https://portablecl.org): `pocl` on Arch, `pocl-opencl-icd` on Ubuntu |

Mesa hides most GPUs from OpenCL until you name their driver: `iris` for Intel, `radeonsi` for AMD, `nouveau` for NVIDIA.
```
RUSTICL_ENABLE=iris spacepixel --api opencl --demo
```
Two things differ from Vulkan. The **GPU time** in reports is that of the kernels alone, not of the whole frame, and
is left out (`-`) if the driver's clock proves wrong at the start. And
`--validate` is not available, because it belongs to Vulkan.

## Direct3D 11
`--api d3d11` is part of the Windows program. Direct3D draws the game itself, so Vulkan is not used at all.

| Sector | What it tests | Tests |
|---|---|---|
| 1 Launch Bay | Buffers of every kind, constant buffers, mapping, copies, clears, state objects, reading state back | 18 |
| 2 Asteroid Belt | Drawing, culling, blending, depth, stencil, multiple targets, multisampling | 24 |
| 3 Nebula | Samplers, mip levels, arrays, cubes, 3D, compressed textures, formats, textures in every shader stage | 21 |
| 4 Warp Gate | Compute, atomics, maths accuracy, geometry and tessellation shaders, stream output, pixel shader writes | 24 |
| 5 Ion Storm | Queries, predication, deferred contexts, fences, conservative rasterization, tiled resources, sharing between devices | 11 |
| 6 Mothership | 3D scenes checked by a CPU ray caster, and the window's back buffer | 5 |
| 7 Event Horizon | Drawing, textures, depth and 3D within the limits of feature level 9 | 19 |

You need Windows 10 or newer. The highest feature level of your GPU is used; `--feature-level` picks a lower one, from
`9_1` to `11_1`. Tests that need more are skipped: 9_1 runs 16, 10_0 up to 65, and 11_1 all of them. Below 11_0 the game is
drawn in a simpler way, and there is no stability mode.

`--device warp` uses Microsoft's software renderer instead of a GPU. That happens by itself if no graphics driver is installed. `--validate` turns on the Direct3D debug layer, which is the optional Windows feature "Graphics Tools".

## Direct3D 12
`--api d3d12` is also part of the Windows program, and draws the game itself. It is newer than the other backends and still growing.

| Sector | What it tests | Tests |
|---|---|---|
| 1 Launch Bay | Buffers, copies, root signatures, descriptors, placed and aliased memory, fences, bundles | 16 |
| 2 Asteroid Belt | Drawing, blending, depth, stencil, multiple targets, multisampling, indirect commands | 12 |
| 3 Nebula | Samplers, mip levels, arrays, cubes, 3D, compressed textures, formats, texture copies | 16 |
| 4 Warp Gate | Compute, atomics, maths accuracy, geometry and tessellation shaders, stream output, pixel shader writes | 19 |
| 5 Ion Storm | Compute and copy queues, recording on several threads, queries, render passes, saved pipelines, residency, reserved resources | 16 |
| 6 Mothership | 3D scenes checked by a CPU ray caster, and the window's back buffers | 5 |
| 7 Event Horizon | Shader model 6: wave and quad operations, 64 and 16-bit types, 64-bit atomics, descriptors picked by index, barycentrics | 22 |
| 8 Deep Field | Mesh and amplification shaders; ray queries, ray tracing pipelines, building, updating and compacting acceleration structures | 9 |
| 9 Dry Dock | Newer additions: enhanced barriers, sampler feedback, view instancing, GPU upload heaps, variable rate shading, root signature 1.1, dynamic depth bias and strip cut, sharing with Direct3D 11, work graphs | 12 |

You need Windows 10 or newer and a GPU with feature level 11_0. `--device warp`, `--validate`, `--stability`, `--fill-memory` and `--bench` work as
with Direct3D 11.

## Stability mode
`spacepixel --stability MINUTES` runs the game for that long while several threads (4 to 8, depending on your CPU)
use the same Vulkan device at once. Fractions work too, such as `0.5`. The threads rotate through five jobs:

| Job | Work | How it is checked |
|---|---|---|
| compute | Long integer computation | Against the same computation on the CPU |
| memory | 16 MB of video memory filled, rearranged and read back | Every value |
| render | A crowded 3D scene with depth testing | Must match its first picture exactly |
| churn | Pipelines, images, buffers and descriptors created and destroyed | Results from the new objects |
| sync | Chained submissions, across two queues where available | Wrong order gives a wrong answer |

With `--api opencl` the jobs are `compute`, `memory`, `churn`, `events` (commands on two queues) and `atomics` (counters
shared by all work-items). With `--api d3d11`, `lists` takes the place of `sync`: command lists recorded on every thread.

The work per job is scaled to your GPU at the start. The report shows FPS and memory over time and ends in **STABLE**
or **UNSTABLE**. It warns, without failing, if the game's FPS or the speed of the jobs drops by more than a quarter (often
heat), or if the program's memory or its GPU memory keeps growing. Small leaks only show in runs of ten minutes or more.

`--test JOB,JOB` runs only these kinds of work, for example `--stability 5 --test churn`. That shows which one leaks or slows
down. On Windows the report also separates the program's own data (`Own MB`) from the memory of the whole process: if only the
latter grows, the driver or Direct3D holds the memory.

`--fill-memory PCT` also fills that share of the free GPU memory (1 to 90%) and rechecks it in turn, 32 MB at a time, with
Vulkan and Direct3D 11. This finds damage in memory that smaller tests never touch. Start low on an integrated GPU: it
shares the computer's RAM, and a high value can make the whole system slow or end other programs.

This is a correctness and concurrency test under load. It isn't designed to reach the highest possible temperature or
power draw. Watch your temperatures on a machine with poor cooling, and press Esc to stop at any time.

## Performance mode
`--bench` measures one kind of GPU work at a time, without a window, in under a minute:

```
spacepixel --bench                                        # before the driver update
spacepixel --bench --baseline results/20261225-113224-intel-bench   # after it
```

It covers fill rate, blending, texture filtering, small triangles, draw calls, compute, copies, upload, readback and
shader compilation. OpenCL has its own six; Direct3D 11 needs feature level 11_0. The output of every benchmark is
checked, so a driver cannot be fast by drawing something wrong.

With `--baseline`, the exit code is 1 if something is more than 10% slower (`--tolerance`) and the measured ranges do not
overlap. Suspects are measured again first. If they do overlap, the report says
that it cannot tell. Close other programs: anything that uses the GPU widens the ranges. Compare only runs on the same computer. Rates of different APIs are close to comparable, but D3D11 leaves
the compilation of HLSL out, while Vulkan and OpenCL time everything.

`--compare OLD NEW` compares two results folders without using the GPU: new failures, tests that are no longer supported,
fixes and speed. It reads normal runs and `--bench` runs. The exit code is 1 if something got worse.

## Results
Each run creates `results/<time>-<device>/` (or `<time>-opencl-<device>`) with `run.log`, `summary.txt`, `results.json` and `report.html`.
Normal runs also write `junit.xml` for CI tools. `--quick` creates `<time>-quick-check` with one `report.html` for everything and the full reports in
folders below it.

**`report.html`** shows everything on one page: the GPU, the driver, all results, and pictures of what went wrong. It is a single
file, so you can send it to others. In the GUI, **Open report** shows it.

**Pictures of failures** are also saved in the folder `failures`: what the test expected, what it got, and the difference (red: wrong,
green: right, dark: not checked). If a test compares no single pixels, only the picture it got is saved. Crashes, hangs and tests without a
picture have none. With more than 40 failures, the page links to the rest of the pictures in this folder, so send the whole folder then.

**Known faults** of a driver are kept apart from new failures. They still count as FAIL, but the reports call them KNOWN and say what is
wrong. If one of these tests passes, the report says that too, as the driver may have been fixed. A known fault can hide a different fault in
the same test, so compare the message with the description.

| Status | Meaning |
|---|---|
| PASS | The feature was used and its output was correct |
| FAIL | Wrong output, an API error, a timeout, a lost device, or a validation error (with `--validate`) |
| SKIPPED | Your driver lacks something the test needs; the reason is logged |
| NOT RUN | The run was ended early |

**FPS** is the frame rate of the whole scene while a feature was active, not the cost of that feature alone.
"1% low" is the average of the slowest 1% of frames.

| Exit code | Meaning |
|---|---|
| 0 | Nothing failed |
| 1 | A test failed, or the stability run found a problem. With `--allow-known`, known faults of the driver do not count |
| 2 | The program could not run or continue, or `--quick` found no GPU driver |
| 3 | Ended early |

## Useful options
| Option | Effect |
|---|---|
| `--quick` | Check every API and GPU and give one verdict. `--api` or `--device` limit it |
| `--api NAME` | `vulkan` (default), `opencl`, `d3d11` or `d3d12` |
| `--device NAME` | Choose a GPU by part of its name or its number; `lavapipe` is Mesa's CPU driver on Linux |
| `--bench` | Measure speed, see [Performance mode](#performance-mode) |
| `--compare OLD NEW` | Compare two results folders, for example of two driver versions |
| `--feature-level L` | Direct3D 11 only: `9_1`, `9_2`, `9_3`, `10_0`, `10_1`, `11_0` or `11_1` |
| `--list` | List the tests and what your GPU supports |
| `--devices` | List the devices of the chosen `--api` |
| `--sector N`, `--test ID` | Run one sector or one test |
| `--skip ID,ID` | Leave tests out, for example if your driver hangs in one |
| `--allow-known` | Known faults of this driver do not change the exit code |
| `--window-ticks N` | Time per feature in 1/60 s (default 120) |
| `--headless` | No window |
| `--disrupt` | Disturb the driver during the tests, see below |
| `--validate` | Turn on the Vulkan validation layers or the Direct3D debug layer, if installed |
| `--help` | Everything else |

`--disrupt` changes the window three times per second while the tests run: sizes from 1x1 to 1600x900, full screen, minimized,
hidden, maximized. It also closes the device and creates a new one between sectors. All results must still be correct. With
`--stability` only the window is disturbed, while the other threads keep working. The window flickers a lot, so do not look at it if you are
sensitive to that. A test that needs a visible window is skipped if the window has none at that moment.
