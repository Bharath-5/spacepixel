# SpacePixel

**A space shooter that tests your GPU.** Every target you shoot is a Vulkan feature being checked live on your
graphics card. Play it yourself, let it play itself, or use it to stress a GPU for as long as you like.

![Gameplay](docs/images/gameplay.gif)

- 263 feature tests in 12 sectors, from basic buffers to ray tracing, mesh shaders, matrix maths and full 3D scenes
- Vendor extensions from AMD, NVIDIA, Intel, Arm and Mesa, tested when your GPU offers them
- Each result is read back from the GPU and compared with the expected value. "It didn't crash" is not a pass
- Pass, fail and skip counts, with average FPS and GPU time for each feature
- A stability mode that loads the GPU from several threads and checks every result

**Contents:** [User guide](#user-guide) · [Build](#build) · [Developer guide](#developer-guide)

---

# User guide

## Quick start
[Build it](#build) first, then:
```
spacepixel                   # play
spacepixel --demo            # it plays itself, prints a summary and exits
spacepixel --stability 5     # stress the GPU for 5 minutes
```
On Linux the program is `./build/spacepixel`. With Visual Studio it is `build\Release\spacepixel.exe`.

You need a GPU and driver with Vulkan 1.3 or newer.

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
| Sector | What it tests | Tests |
|---|---|---|
| 1 Launch Bay | Memory, buffers, copies, synchronization, descriptors | 12 |
| 2 Asteroid Belt | Drawing, blending, depth, textures, multisampling | 29 |
| 3 Nebula | Compute, tessellation, geometry shaders, queries, sparse memory | 19 |
| 4 Warp Gate | Vulkan 1.1 and 1.2 | 25 |
| 5 Ion Storm | Vulkan 1.3 and 1.4 | 26 |
| 6 Mothership | Ray tracing, mesh shaders, other extensions, presentation | 29 |
| 7 Event Horizon | Robustness, descriptor heaps, present timing, variable pointers | 14 |
| 8 Deep Field | 3D scenes: meshes and depth, perspective, shadow mapping, skybox | 4 |
| 9 Dry Dock | Separate compute and transfer queues, and the less common parts of core Vulkan | 33 |
| 10 Nova Core | All ray tracing stages, cooperative matrices, new number formats, generated commands | 17 |
| 11 Outer Rim | Recent extensions: device address commands, pipeline binaries, feedback loops, HDR | 34 |
| 12 Xenotech | Vendor extensions: AMD, NVIDIA, Intel, Mesa, Arm | 21 |

No GPU supports everything, so some tests are always skipped. If you have more than one GPU, a dedicated one is chosen
first; use `--device` to pick another.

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

The work per job is scaled to your GPU at the start. The report shows FPS and memory over time and ends in **STABLE**
or **UNSTABLE**. It warns, without failing, if FPS drops by more than a quarter (often heat) or memory keeps growing.

This is a correctness and concurrency test under load. It isn't designed to reach the highest possible temperature or
power draw. Watch your temperatures on a machine with poor cooling, and press Esc to stop at any time.

## Results
Each run creates `results/<time>-<device>/` with `run.log`, `summary.txt` and `results.json`. Normal runs also
write `junit.xml` for CI tools.

| Status | Meaning |
|---|---|
| PASS | The feature was used and its output was correct |
| FAIL | Wrong output, a Vulkan error, a timeout, a lost device, or a validation error (with `--validate`) |
| SKIPPED | Your driver lacks something the test needs; the reason is logged |
| NOT RUN | The run was ended early |

**FPS** is the frame rate of the whole scene while a feature was active, not the cost of that feature alone.
"1% low" is the average of the slowest 1% of frames.

| Exit code | Meaning |
|---|---|
| 0 | Nothing failed |
| 1 | A test failed, or the stability run found a problem |
| 2 | The program could not run or continue |
| 3 | Ended early |

## Useful options
| Option | Effect |
|---|---|
| `--device NAME` | Choose a GPU by part of its name or its number; `lavapipe` is Mesa's CPU driver on Linux |
| `--list` | List the tests and what your GPU supports |
| `--sector N`, `--test ID` | Run one sector or one test |
| `--window-ticks N` | Time per feature in 1/60 s (default 120) |
| `--headless` | No window |
| `--validate` | Turn on the Vulkan validation layers, if installed |
| `--help` | Everything else |

---

# Build
You need a C++20 compiler, CMake, Python 3 and the shader tools `glslc`, `spirv-as` and `spirv-val`. SDL3, glm, volk
and the Vulkan headers are downloaded automatically if your system has no suitable version.

What has been checked so far:

| Target | Status |
|---|---|
| Linux x64 | Built and tested on Intel graphics and on lavapipe |
| Linux x86 | Builds in CI, not run on a GPU |
| Windows x64, x86, ARM64 | Builds with Visual Studio (CI) and from Linux with llvm-mingw. **Not yet run on Windows** |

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
1. [Visual Studio 2022](https://visualstudio.microsoft.com/) with "Desktop development with C++". For ARM64 also add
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

## Problems
| Message | Fix |
|---|---|
| `Could not find GLSLC` | Install the Vulkan SDK and open a new terminal, or set `VULKAN_SDK` |
| Many tests are skipped | Normal on older GPUs. Update your driver; the summary gives each reason |
| `solid_rect` fails on lavapipe | A known driver problem, [explained below](#known-driver-issue) |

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
                    └── Vulkan: context, swapchain, renderer, Env, tests, stress
```
| Path | Contents |
|---|---|
| `src/game` | Simulation, autopilot, HUD. No graphics API. `sectors.h` lists the sectors |
| `src/harness` | `runner` (order, phases, recovery, watchdog), `stability`, FPS statistics, reports. No graphics API |
| `src/backend/backend.h` | The interface a new graphics API implements, and its registry |
| `src/backend/vulkan` | `context` (device), `swapchain`, `backend` (renderer), `env` (what a test may use), `stress`, `tests/` |
| `src/platform.*` | The few operating system differences |
| `shaders/*.glsl` | Shader bundles, split at `//@ name.stage` and compiled at build time. `.spvasm` sections are SPIR-V |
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

**A sector:** add a row to `sectors.h` and a `tests/*.cpp` file with `SUITE(N) { ... }`.

**A stress job:** add a `Job` in `stress.cpp` and list it in `kKinds`. Submit through `vk.submit`, which locks the queue.

**A graphics API:** implement `Backend` and add one `register...Backend(registry)` call in `main.cpp`. The stress
methods are optional.

**A report format:** add a `ReportSink` and list it in the `Report` constructor.

## Testing your changes
```
ctest --test-dir build -j2                                         # no GPU needed: runner logic, and everything on lavapipe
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

## Known driver issue
`solid_rect` fails on lavapipe (Mesa 26.3.3). A solid rectangle whose corner starts at or past the centre
of an RGBA8 target is written as zeros. `LP_PERF=no_rast_linear` makes it pass, which points to
llvmpipe's linear rasterizer. It is left failing on purpose.

## Tests that have never run
Neither development driver (Intel HD 530, lavapipe) supports what these need. They compile, but expect that some may need a
fix on first contact with real hardware. If you have such a GPU, please run `spacepixel --demo --validate` and open an
issue with the `summary.txt`.

| Needs | Tests |
|---|---|
| A separate transfer queue | `async_transfer` |
| A recent GPU | `fragment_shading_rate`, `shading_rate_image`, `conservative_raster`, `barycentrics`, `bfloat16`, `float8`, `rt_reorder`, `opacity_micromap`, `cooperative_vector` |
| AMD | `amd_*` except `amd_buffer_marker` |
| NVIDIA | `nv_*` except `nv_compute_derivatives` and `nv_cooperative_matrix2` |
| Arm | `arm_core_builtins` |

`async_compute` has only run on Intel with Mesa's debug setting `ANV_QUEUE_OVERRIDE=gc=1,c=1`.

## Coverage
Compared by name with the Vulkan 1.4.370 registry. "Covered" means used by at least one test, not every variation.

| Area | Covered |
|---|---|
| Core 1.0 to 1.4 feature bits | 134 of 150 |
| Core 1.0 to 1.4 commands | 219 of 234 |
| KHR and EXT extensions not merged into core | 93 of 166 |
| Vendor extensions | 22 of 134 |
| Vulkan Video | 0 of 16 |

`summary.txt` also lists every feature and extension your driver reports that no test uses. Not included: Vulkan Video,
memory decompression, maintenance 12, most vendor extensions, and other graphics APIs (DirectX 11 and 12, DXR, OpenCL).
`hdr_metadata` can only check that presenting still works, because the metadata cannot be read back.

---

# License
[MIT](LICENSE)
