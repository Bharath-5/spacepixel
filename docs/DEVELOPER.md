# Build
You need a C++20 compiler, CMake, Python 3 and the shader tools `glslc`, `spirv-as` and `spirv-val`. SDL3, glm, volk
and the Vulkan and OpenCL headers are downloaded automatically if your system has no suitable version.

What has been checked so far:

| Target | Status |
|---|---|
| Linux x64 | Built and tested on Intel graphics, on lavapipe (Vulkan) and on PoCL (OpenCL) |
| Linux x86 | Builds in CI, not run on a GPU |
| Windows x64, x86, ARM64 | Builds with Visual Studio (CI) and from Linux with llvm-mingw. x64 tested on NVIDIA and Intel GPUs, all three on WARP |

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
| `no OpenCL device found` or `no OpenCL GPU found` | Install an [OpenCL driver](GUIDE.md#opencl). With Mesa, also set `RUSTICL_ENABLE` |
| `solid_rect` fails on lavapipe, `profiling` on Mesa OpenCL, or `subgroup_ballot` and `suggested_size` on PoCL | Known driver problems, [explained below](KNOWN-ISSUES.md) |

---

# Developer guide

![3D tests in sector 8](images/deep-field.png)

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

## Tests that have never run
None of the drivers tried so far (Intel HD 530, lavapipe, NVIDIA RTX 3050) supports what these need. They compile, but expect that some may need a
fix on first contact with real hardware. If you have such a GPU, please run `spacepixel --demo --validate` and open an
issue with the `summary.txt`.

| Needs | Tests |
|---|---|
| A recent GPU | `float8` |
| AMD | `amd_*` except `amd_buffer_marker` |
| Arm | `arm_core_builtins` |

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
