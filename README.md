# SpacePixel

A space shooter that tests your GPU: it checks Vulkan features as you play. Each feature gets a "core" in the
scene that displays that feature's live GPU output. A progress bar shows what is covered and what is left.

## Build
```
sudo pacman -S --needed vulkan-intel vulkan-swrast vulkan-headers vulkan-validation-layers vulkan-tools volk cmake ninja sdl3 glm shaderc
cmake -S . -B build -G Ninja && cmake --build build
```

## Run
```
./build/spacepixel                           # play: arrows/WASD move, space fires, Esc quits
./build/spacepixel --demo                    # plays itself, prints the summary, exits
./build/spacepixel --demo --device lavapipe  # same, on Mesa's CPU driver
./build/spacepixel --headless --tests-only --window-ticks 3 --validate   # quick regression check
./build/spacepixel --help
```
Exit code: 0 if nothing failed, 1 if a test failed, 2 on an error, 3 if the run ended early.

## Test
```
ctest --test-dir build -j2                 # runner logic, plus every sector on lavapipe
cmake -S . -B build-asan -G Ninja -DSPACEPIXEL_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug   # memory errors and leaks
```
With the validation layers installed, the lavapipe tests also fail on API misuse and on GPU objects that are
never destroyed. LeakSanitizer can report leaks from "unknown module": those are caches inside graphics
drivers or SDL that were unloaded before the check.

## Results
Each run writes `results/<time>-<device>/` with `run.log`, `results.json`, `summary.txt` and `junit.xml` (for CI).

| Status | Meaning |
|---|---|
| PASS | The feature was used and its output, read back from the GPU or API, matched the expected value, both before and after its window |
| FAIL | Wrong output, a Vulkan error, a timeout, a lost device, or a validation error (with `--validate`) |
| SKIPPED | The driver lacks something the test needs; the reason is logged |
| NOT RUN | The run was ended early |

- **FPS** is the whole scene's frame rate while a feature was active, not that feature's isolated cost.
  Setup and readback frames are excluded. "1% low" is the average of the slowest 1% of frames.
- Tests with nothing to draw (e.g. global priority) only run their check; their FPS is simply the scene's.
- `summary.txt` also lists every feature bit and extension the driver reports that no test covers.
- `--inject-fail all` corrupts every readback. Every test that runs must then fail.
- `--inject-hang` and `--inject-lost` check recovery. A hung or lost device is replaced and the run goes on. If a
  driver call never returns at all, a watchdog writes the report and exits with code 2.
- Tests with a `side` list run on a private device, so features that slow shaders down (robust access) do not
  affect the rest of the game.
- A seed gives the same game at any frame rate; compare the "Game hash" line of completed runs.

## Known driver issue
`solid_rect` fails on lavapipe (Mesa 26.3.3). A solid rectangle whose corner starts at or past the centre
of an RGBA8 target is written as zeros. `LP_PERF=no_rast_linear` makes it pass, which points to
llvmpipe's linear rasterizer. It is left failing on purpose.

## Code
| Path | Contents |
|---|---|
| `src/game` | Simulation, autopilot, HUD. Produces a `DrawList`; no graphics API. `sectors.h` lists the sectors |
| `src/harness` | `runner` (order, phases, recovery, watchdog), FPS statistics, reports. No graphics API |
| `src/backend/backend.h` | The interface a new API implements, and the registry it is added to |
| `src/backend/vulkan` | `context` (device), `swapchain`, `backend` (renderer), `env` (what a test may use), `tests/` |
| `shaders/*.glsl` | Shader bundles, split at `//@ name.stage` and compiled at build time; `.spvasm` sections are SPIR-V |
| `tests/runner_test.cpp` | Runner checks with a scripted backend; needs no GPU |

**Add a Vulkan test:** push a `TestDef` in any `tests/*.cpp` suite. Give it an id, a name, the features or extensions it
needs, and a function that creates resources through `Env` and sets `e.frame` (recorded every game frame) or
`e.step` (own submits), and `e.check` (runs on the result at t = 0). The needed extensions are then enabled automatically.
Read results only through `Env` (`px`, `data`, `grid`, `obs`) so that `--inject-fail` can corrupt them.

**Add a sector:** add a row to `sectors.h` and a `tests/*.cpp` file with `SUITE(N) { ... }`.

**Add a graphics API:** implement `Backend` and add one `register...Backend(registry)` call in `main.cpp`.

**Add a report format:** add a `ReportSink` and list it in the `Report` constructor.
