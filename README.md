# SpacePixel

**A space shooter that tests your GPU.** Every target you shoot is a Vulkan, OpenCL or Direct3D feature being checked live
on your graphics card. Play it yourself, let it play itself, or use it to stress a GPU for as long as you like.

![Gameplay](docs/images/gameplay.gif)

- 305 Vulkan tests in 12 sectors, from basic buffers to ray tracing, mesh shaders, matrix maths and full 3D scenes
- 101 OpenCL tests in 6 sectors, from buffers and images to shared memory, SPIR-V kernels and subgroups
- 122 Direct3D 11 tests in 7 sectors, for feature levels 9_1 to 11_1, from buffers and blending to tessellation, command lists and 3D scenes (Windows)
- 127 Direct3D 12 tests in 9 sectors, up to ray tracing, mesh shaders and work graphs (Windows)
- Vendor extensions from AMD, NVIDIA, Intel, Arm and Mesa, tested when your GPU offers them
- Each result is read back from the GPU and compared with the expected value. "It didn't crash" is not a pass
- Pass, fail and skip counts, with average FPS and GPU time for each feature
- A stability mode that loads the GPU from several threads and checks every result
- A window to choose everything in, and a command line for scripts

**Contents:** [User guide](#user-guide) · [Build](#build) · [Developer guide](#developer-guide)

---

# User guide

## Quick start
[Build it](#build) first, then double-click the program, or start it without options. A window opens in which you choose what to do,
the API, the GPU, the tests and everything else, and which shows the results:

![The window](docs/images/gui.png)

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
| ![Warp tunnel](docs/images/warp.gif) | ![Mothership](docs/images/mothership.png) |
| 3D warp tunnel between sectors | The 3D mothership in sector 6 |
| ![Boss](docs/images/boss.png) | ![Stability mode](docs/images/stability.png) |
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

---

# Build
You need a C++20 compiler, CMake, Python 3 and the shader tools `glslc`, `spirv-as` and `spirv-val`. SDL3, glm, volk
and the Vulkan and OpenCL headers are downloaded automatically if your system has no suitable version.

What has been checked so far:

| Target | Status |
|---|---|
| Linux x64 | Built and tested on Intel graphics, on lavapipe (Vulkan) and on PoCL (OpenCL) |
| Linux x86 | Builds in CI, not run on a GPU |
| Windows x64, x86, ARM64 | Builds with Visual Studio (CI) and from Linux with llvm-mingw. x64 tested on an NVIDIA GPU, all three on WARP |

Direct3D 11 runs on Windows with WARP, Microsoft's software renderer, for x64, x86 and ARM64 (GitHub Actions), and through Wine
11.23 on Linux (Intel graphics, with Wine's own Direct3D and with DXVK 3.2.1). All of its
tests pass on Windows x64 with an NVIDIA RTX 3050 Laptop GPU (driver 610.91).

The OpenCL library is not needed to build. It is loaded when you use `--api opencl`.

If you run it on one of the unconfirmed targets, please open an issue with the result.

## Linux x64
Arch Linux (also install the Vulkan driver for your GPU: `vulkan-intel`, `vulkan-radeon` or `nvidia-utils`):
```
sudo pacman -S --needed base-devel cmake ninja python sdl3 glm volk vulkan-headers shaderc spirv-tools vulkan-validation-layers vulkan-swrast
```
Ubuntu 24.04:
```
sudo apt install g++-14 cmake ninja-build python3 mesa-vulkan-drivers libwayland-dev libxkbcommon-dev wayland-protocols \
  libegl-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev
```
On Ubuntu, take the shader tools from the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home), because the packaged ones
may be too old. Run `source setup-env.sh` from the SDK, and add `-DCMAKE_CXX_COMPILER=g++-14` to the first command below.

Then, on any distribution:
```
cmake -S . -B build -G Ninja
cmake --build build
./build/spacepixel
```

## Linux x86 (32-bit)
Install the 32-bit compiler libraries (`g++-14-multilib` on Ubuntu, `lib32-gcc-libs` and `lib32-glibc` from multilib on
Arch), then:
```
cmake -S . -B build32 -G Ninja -DSPACEPIXEL_FETCH_DEPS=ON -DCMAKE_C_FLAGS=-m32 -DCMAKE_CXX_FLAGS=-m32
cmake --build build32
```
Opening a window also needs 32-bit Wayland or X11 development libraries. Without them, add
`-DSDL_UNIX_CONSOLE_BUILD=ON` and run with `--headless`. Running needs a 32-bit Vulkan loader and driver
(`lib32-vulkan-icd-loader` and, for example, `lib32-vulkan-intel` on Arch).

## Windows: x64, x86 and ARM64 (Windows on Arm)
Install:
1. [Visual Studio 2022](https://visualstudio.microsoft.com/) with "Desktop development with C++" and a Windows SDK of version 10.0.22621 or newer. For ARM64 also add
   the "MSVC ARM64 build tools" component.
2. The [Vulkan SDK](https://vulkan.lunarg.com/sdk/home), which provides the shader tools. There is a separate
   download for Windows on Arm.
3. [Python 3](https://www.python.org/downloads/) and [Git](https://git-scm.com/).

Open a **new** "Developer PowerShell for VS 2022", go to the project folder, and pick your target:

| Target | Configure command |
|---|---|
| x64 | `cmake -S . -B build -A x64` |
| x86 (32-bit) | `cmake -S . -B build -A Win32` |
| ARM64 (Windows on Arm) | `cmake -S . -B build -A ARM64` |

```
cmake --build build --config Release
.\build\Release\spacepixel.exe
```
Use a separate build folder for each target. All three can be built on an x64 PC; the ARM64 program only runs on an
Arm device, whose GPU driver must support Vulkan 1.3.

## Windows programs from Linux
With [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) unpacked somewhere, and `ARCH` set to `x86_64`,
`i686` or `aarch64`:
```
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake -DARCH=aarch64 -DLLVM_MINGW=/path/to/llvm-mingw
cmake --build build-win
```
`tools/wine.sh` runs the result with Wine, which is a quick way to test Direct3D 11 without Windows. The first word picks
the implementation: Wine's own (`wined3d`), or [DXVK](https://github.com/doitsujin/dxvk/releases) unpacked in the folder `DXVK`:
```
tools/wine.sh wined3d build-win/spacepixel.exe --api d3d11 --demo
DXVK=/path/to/dxvk tools/wine.sh dxvk build-win/spacepixel.exe --api d3d11 --demo
```
For Direct3D 12, `dxvk` also uses [vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton/releases), unpacked in the folder `VKD3D`.
Tests whose shaders Wine's compiler cannot build yet are skipped there. With Microsoft's compiler that would be a failure.

## Problems
| Message | Fix |
|---|---|
| `Could not find GLSLC` | Install the Vulkan SDK and open a new terminal, or set `VULKAN_SDK` |
| Many tests are skipped | Normal on older GPUs. Update your driver; the summary gives each reason |
| `no OpenCL device found` or `no OpenCL GPU found` | Install an [OpenCL driver](#opencl). With Mesa, also set `RUSTICL_ENABLE` |
| `solid_rect` fails on lavapipe, `profiling` on Mesa OpenCL, or `subgroup_ballot` and `suggested_size` on PoCL | Known driver problems, [explained below](#known-driver-issues) |

---

# Developer guide

![3D tests in sector 8](docs/images/deep-field.png)

*Sector 8. Each core shows a live test: overlapping 3D meshes, a floor in perspective, a shadow, and a skybox.*

## How it fits together
```
main.cpp ── Runner (normal run) or StabilityRunner (--stability)
              ├── Game      simulation, autopilot, HUD → DrawList (sprites and 3D cubes)
              ├── Report    run.log and one file per format
              └── Backend   draws the DrawList, runs tests, provides stress load
                    ├── Vulkan: context, swapchain, renderer, Env, tests, stress
                    ├── OpenCL: context, Env, tests, stress; draws through the Vulkan renderer
                    ├── Direct3D 11: context, renderer, Env, tests, stress (Windows only)
                    └── Direct3D 12: the same, with its own Env; shares the HLSL shaders
```
| Path | Contents |
|---|---|
| `src/game` | Simulation, autopilot, HUD. No graphics API. `sectors.h` lists the sectors |
| `src/harness` | `runner` (order, phases, recovery, watchdog), `stability`, FPS statistics, reports. No graphics API |
| `src/backend/backend.h` | The interface a new graphics API implements, and its registry |
| `src/backend/vulkan` | `context` (device), `swapchain`, `backend` (renderer), `env` (what a test may use), `stress`, `tests/` |
| `src/backend/opencl` | `context` (loading, device choice), `env`, `stress`, `tests/`. Drawing goes through the small `Renderer` interface |
| `src/backend/d3d11` | `context` (device), `backend` (renderer and window), `env`, `stress`, `tests/` |
| `src/backend/d3d12` | The same for Direct3D 12. `Cmd` in `dx12.h` tracks resource states and records barriers |
| `src/backend/raycast.h` | The CPU ray caster that makes the reference pictures of the 3D tests |
| `src/platform.*` | The few operating system differences |
| `shaders/*.glsl` | Shader bundles, split at `//@ name.stage` and compiled at build time. `.spvasm` sections are SPIR-V |
| `kernels/*.cl` | OpenCL C, split at `//@ name`, built by the driver at run time. `.spvasm` files are assembled at build time |
| `hlsl/*.hlsl` | HLSL, split at `//@ name.stage`, compiled at run time by `d3dcompiler_47.dll`, a part of Windows |
| `hlsl6/*.hlsl` | Shader model 6, split at `//@ name.stage model`, compiled at build time by `dxc` from the Vulkan SDK. Without `dxc`, sector 7 of Direct3D 12 is skipped |
| `tests/opencl_env_test.cpp` | OpenCL error handling: failed commands, lost devices, memory still in use |
| `tests/runner_test.cpp` | Runner and stability checks with a scripted backend; needs no GPU |

All progress is counted in 60 Hz ticks, so a seed gives the same game at any frame rate. Compare the "Game hash" line of
completed runs. Stability runs last a fixed time instead, so they are not repeatable in this way.

## 3D rendering
The game draws real 3D geometry with a perspective camera, a depth buffer and lighting: the warp tunnels, the mothership and
the drifting debris. Sector 8 tests complete 3D scenes, using indexed meshes with back-face culling, and compares the
pixels with a small ray caster on the CPU. Pixels at edges are left out, because rounding may differ between GPUs.
3D and cube textures, tessellation, geometry shaders, mesh shaders and ray tracing have their own tests in other sectors.

## Extending it
**A Vulkan test:** push a `TestDef` in any `tests/*.cpp` suite. This is a complete one:
```cpp
T.push_back({3, "my_test", "MY FEATURE", {"shaderInt64"}, {}, [](Env& e) {
    auto out = e.out();                                                // 4096 values the CPU can read
    auto cs = e.cs("my.comp", {sb(0, out)});                           // shader from shaders/*.glsl
    e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, cs, 64); };  // recorded in every game frame
    e.check = [=, &e] { e.grid(out, pat, "my result"); };              // compared with the expected pattern
}});
```
- The fourth field lists needed features, extensions or versions (`api:1.4`). They are enabled automatically, and the test is
  skipped if one is missing.
- Use `e.step` instead of `e.frame` for tests that submit their own work.
- Read results only through `Env` (`px`, `data`, `grid`, `obs`), so that `--inject-fail` can corrupt them.

**An OpenCL test:** the same idea, with a kernel called `k` in `kernels/*.cl`:
```cpp
T.push_back({3, "my_test", "MY FEATURE", {"cl_khr_fp16"}, {}, [](Env& e) {
    auto out = e.out();
    auto k = e.args(e.kernel("my_kernel"), out);                       // the section "//@ my_kernel"
    e.frame = [=, &e](float) { e.go(k, {4096}); };                     // enqueued in every game frame
    e.check = [=, &e] { e.grid(out, pat, "my result"); };
}});
```
Needs can be extensions, `__opencl_c_*` features, versions (`cl:2.1`) or the words listed in `Cl::missing`.

**A Direct3D 11 test:** the same again, with a shader in `hlsl/*.hlsl`:
```cpp
T.push_back({4, "my_test", "MY FEATURE", {"doubles"}, {}, [](Env& e) {
    auto out = e.out(); auto s = e.cs("my_shader");                    // the section "//@ my_shader.cs"
    e.frame = [=, &e](Ctx c, float) { e.go(c, s, {out.u.Get()}); };    // issued in every game frame
    e.check = [=, &e] { e.grid(out, pat, "my result"); };
}});
```
Needs are the words listed in `Dx::missing`. After the function you can name the lowest feature level (`L9_1` to `L10_1`; 11_0
if left out). Shaders for level 9 have names that start with `old_` and cannot use integers.

**A Direct3D 12 test:** shaders are shared with Direct3D 11. Resources are bound through a `Set`, and `c.to` moves a resource into the state it needs:
```cpp
T.push_back({4, "my_test", "MY FEATURE", {"doubles"}, {}, [](Env& e) {
    auto out = e.out(); auto s = e.set({.uav = {out}}); auto p = e.cs("my_shader");
    e.frame = [=, &e](Cmd& c, float) { c.to(out, kUavState); e.go(c, p, s); };
    e.check = [=, &e] { e.grid(out, pat, "my result"); };
}});
```

**A sector:** add a row to `sectors.h` and a `tests/*.cpp` file with `SUITE(N) { ... }` (`OCL_SUITE` for OpenCL, `DX_SUITE` for Direct3D 11, `D12_SUITE` for Direct3D 12).

**An option:** add it to `src/options.cpp`, which also holds the rules about what works together, and to `src/gui/plan.*` and `src/gui/gui.cpp`, so that
it can be chosen in the window. `gui_test` checks that every combination the window allows is accepted.

**A stress job:** add it to the backend's `stress.cpp`; the threads are shared code in `src/harness/stress_pool`. In Vulkan,
submit through `vk.submit`, which locks the queue.

**An API:** implement `Backend` and add one `register...Backend(registry)` call in `main.cpp`. The stress methods are
optional. An API that cannot draw takes a `Renderer`, as `src/backend/opencl/backend.cpp` does, and hands it a 64x64
picture for the core.

**A report format:** add a `ReportSink` and list it in the `Report` constructor.

## Testing your changes
```
ctest --test-dir build -j2                                         # no GPU needed: runner logic, and everything on lavapipe and PoCL
./build/spacepixel --headless --tests-only --window-ticks 3 --validate    # quick check on your GPU
./build/spacepixel --headless --tests-only --inject-fail all              # every test that runs must FAIL
cmake -S . -B build-asan -G Ninja -DSPACEPIXEL_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug   # memory errors and leaks
```
- `--inject-fail all` also works with `--stability`, and there it must end in UNSTABLE.
- `--inject-hang ID` and `--inject-lost ID` check recovery. If a driver call never returns, a watchdog writes the
  report and exits with code 2, or 1 in stability mode.
- Sanitizers can report leaks or data races inside graphics drivers and SDL, which they cannot see into properly.
- `--record DIR` saves pictures at 20 per second of game time. The GIFs here were made from those with `ffmpeg`. A minute
  of game time takes about 3.3 GB.

## Known driver issues
These tests are left failing on purpose. The program knows them too, from the table in `src/harness/known.cpp`: if you find a new
driver fault, add it there and here.

`solid_rect` fails on lavapipe (Mesa 26.3.3). A solid rectangle whose corner starts at or past the centre
of an RGBA8 target is written as zeros. `LP_PERF=no_rast_linear` makes it pass, which points to
llvmpipe's linear rasterizer.

`dynamic_logic_op` fails on lavapipe (Mesa 26.3.3). A second `vkCmdSetLogicOpEXT` has no effect until some other state changes:
turning the logic operation off and on again, or binding the same pipeline once more, makes it pass.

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

`stream_output` fails there with Direct3D 12: some captured values are 0. Which ones differs between runs, and the cause is not known.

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

## Tests that have never run
None of the drivers tried so far (Intel HD 530, lavapipe, NVIDIA RTX 3050) supports what these need. They compile, but expect that some may need a
fix on first contact with real hardware. If you have such a GPU, please run `spacepixel --demo --validate` and open an
issue with the `summary.txt`.

| Needs | Tests |
|---|---|
| A recent GPU | `float8`, `dynamic_conservative` |
| AMD | `amd_*` except `amd_buffer_marker` |
| Arm | `arm_core_builtins` |
| Variable rate shading tier 2 (Direct3D 12) | `shading_rate_image` |

`async_compute` has only run on Intel with Mesa's debug setting `ANV_QUEUE_OVERRIDE=gc=1,c=1`.

`float_atomics` never ends on PoCL 5.0, the version in Ubuntu 24.04: a single `atomic_fetch_min` on a float is enough. The
CPU threads stay busy for ever, so the run stops there. Use
`--skip float_atomics,local_float_atomics,float_add,double_atomics` or a newer PoCL; 7.2 is fine.

Wine cannot run these Direct3D 11 tests, but they pass on Windows with WARP, except as noted above: `append_consume`, `uav_counter`,
`counter_*`, `bit_reverse`, `doubles`, `conservative_raster`, `tiled_resources`, `tile_copies` and `shared_texture`.

OpenCL tests that have never run: `non_uniform_groups`, `pipes`, `device_queue` and `command_buffer_update`. Everything else has
passed on Mesa (Intel HD 530) or PoCL, except `subgroup_ballot`, which has passed on Mesa.

## Coverage
Compared by name with the Vulkan 1.4.370 registry. "Covered" means used by at least one test, not every variation.

| Area | Covered |
|---|---|
| Core 1.0 to 1.4 feature bits | 136 of 150 |
| Core 1.0 to 1.4 commands | 219 of 234 |
| KHR and EXT extensions not merged into core | 105 of 166 |
| Vendor extensions | 22 of 134 |
| Vulkan Video | 0 of 16 |

`summary.txt` also lists every feature and extension your driver reports that no test uses. These are gaps in SpacePixel, not
faults of the driver. Entries with nothing to test, such as notes for shader tools, are listed apart. Not included: Vulkan Video,
memory decompression, maintenance 12, and most vendor extensions.
`hdr_metadata` can only check that presenting still works, because the metadata cannot be read back.

For OpenCL, compared with the headers of 2026.05.29:

| Area | Covered |
|---|---|
| Core 1.0 to 3.0 functions | 87 of 115 (most of the others are deprecated, reference counting, or simple queries) |
| `cl_khr` and `cl_ext` extensions | 33 of 77 |
| Vendor extensions | 2 of 49 |

Not included: sharing memory directly with Vulkan or other APIs, and tensors.

Direct3D 11 has no list of extensions to compare with. Not included: video, performance counters, dynamic shader linkage,
protected content, and the newer variants of functions that are tested in their older form.

Direct3D 12, not included yet: sharing between programs, and video.

---

# License
[MIT](LICENSE). The window uses [Dear ImGui](https://github.com/ocornut/imgui), also under the MIT licence; its text comes with the program as `LICENSE-imgui.txt`.
