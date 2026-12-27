#include "harness/known.h"
#include "platform.h"

namespace {
constexpr int kServer2022 = 20348;                               // WARP is a part of Windows, so the Windows build says which one it is
struct Fault { const char *api, *driver, *test, *seen, *why; int firstBuild = 0, lastBuild = 0, bits = 0; bool sometimes = false; };   // 0: any; sometimes: the test also passes with the fault
// A new version of a driver keeps its faults until a run shows otherwise: reports say when one of these tests passes.
const Fault kFaults[] = {
    {"vulkan", "nvidia", "float_controls2", "610.91 and 621.47", "The driver simplifies (x + 2^24) - 2^24 to x although FPFastMathMode None forbids it. Reported to NVIDIA"},
    {"vulkan", "nvidia", "sliced_3d_view", "610.91 and 621.47", "Pixels written through a view of 1 or 2 slices of a 3D image land in the wrong place. Reported to NVIDIA"},
    {"vulkan", "intel-windows", "subgroup_size", "31.0.101.4502", "With a required subgroup size, a constant in the shader's result is lost"},
    {"vulkan", "intel-windows", "dynamic_depth_clamp", "31.0.101.4502", "Turning clamping off with vkCmdSetDepthClampEnableEXT does not turn clipping on"},
    {"vulkan", "intel-windows", "dynamic_depth_range", "31.0.101.4502", "vkCmdSetDepthClipNegativeOneToOneEXT has no effect"},
    {"vulkan", "intel-windows", "ycbcr_444", "31.0.101.4502", "The driver crashes with a two-plane 4:4:4 image although it reports support"},
    {"d3d12", "intel-windows", "stream_output", "31.0.101.4502", "Colours captured from a geometry shader are lost, positions are right"},
    {"opencl", "intel-windows", "svm_free_queued", "31.0.101.4502", "The driver crashes when shared memory is freed in a queue with a callback", 0, 0, 0, true},
    {"d3d11", "intel-windows", "tile_copies", "31.0.101.4502", "The device is lost with an internal driver error after tiles of a buffer are mapped"},
    {"vulkan", "intel-mesa", "shader_clock", "Mesa 26.3.3, HD Graphics 530", "The shader clock sometimes starts again from a small value while a shader runs, so time goes backwards", 0, 0, 0, true},
    {"vulkan", "lavapipe", "solid_rect", "Mesa 26.3.3", "A solid rectangle that starts at or past the centre of the target is written as zeros"},
    {"vulkan", "lavapipe", "dynamic_logic_op", "Mesa 26.3.3", "A second vkCmdSetLogicOpEXT has no effect until some other state changes"},
    {"vulkan", "lavapipe", "memory_budget", "Mesa 26.3.3", "The 32-bit Windows build reports a budget larger than the heap", 1, 0, 32},
    {"opencl", "rusticl", "profiling", "Mesa 26.3.3", "Reports about 0.001 ms for kernels that take hundreds of milliseconds"},
    {"opencl", "pocl", "subgroup_ballot", "PoCL 7.2", "The driver reports cl_khr_subgroup_ballot, but its kernel library lacks some of the functions"},
    {"opencl", "pocl", "suggested_size", "PoCL 7.2", "clGetKernelSuggestedLocalWorkSizeKHR writes three values even for a one-dimensional range"},
    {"d3d11", "dxvk", "viewport_scissor", "DXVK 3.2.1", "A scissor that starts left of or above the viewport is moved but keeps its size"},
    {"d3d11", "dxvk", "predication", "DXVK 3.2.1", "Not implemented"},
    {"d3d11", "dxvk", "stream_output_vs", "DXVK 3.2.1", "Triangles captured from a vertex shader are lost"},
    {"d3d11", "dxvk", "resource_min_lod", "DXVK 3.2.1", "SetResourceMinLOD has no effect"},
    {"d3d11", "wine", "predication", "Wine 11.23", "Not implemented"},
    {"d3d11", "wine", "stream_output_vs", "Wine 11.23", "Triangles captured from a vertex shader are lost"},
    {"d3d11", "wine", "stream_output", "Wine 11.23", "DrawAuto is not implemented"},
    {"d3d11", "wine", "timestamps", "Wine 11.23", "The time of compute work is not measured"},
    {"d3d11", "wine", "resource_min_lod", "Wine 11.23", "SetResourceMinLOD has no effect"},
    {"d3d12", "vkd3d-proton", "viewport_scissor", "vkd3d-proton 3.2", "A scissor that starts left of or above the viewport is moved but keeps its size"},
    {"d3d12", "vkd3d-proton", "predication", "vkd3d-proton 3.2", "Draws are left out although the value allows them"},
    {"d3d12", "vkd3d-proton", "indirect_constants", "vkd3d-proton 3.2", "Root constants from an indirect buffer have no effect without a Vulkan extension this GPU may lack"},
    {"d3d12", "wine", "indirect_constants", "Wine 11.23", "Root constants from an indirect buffer have no effect"},
    {"d3d12", "wine", "bundles", "Wine 11.23", "Not implemented"},
    {"d3d12", "wine", "immediate_writes", "Wine 11.23", "Not implemented"},
    {"d3d12", "wine", "render_passes", "Wine 11.23", "Not implemented"},
    {"d3d12", "wine", "cached_pipeline", "Wine 11.23", "Not implemented"},
    {"d3d12", "warp", "wave_lanes", "Windows Server 2022", "The device is lost", 1, kServer2022},
    {"d3d12", "warp", "wave_arithmetic", "Windows Server 2022", "The device is lost", 1, kServer2022},
    {"d3d12", "warp", "wave_prefix", "Windows Server 2022", "The device is lost", 1, kServer2022},
    {"d3d12", "warp", "int64", "Windows Server 2022", "Wrong results", 1, kServer2022},
    {"d3d12", "warp", "barycentrics_clipped", "Windows Server 2022 and 2025, and Windows 11", "The weights are wrong if a triangle reaches far beyond the picture"},
    {"d3d12", "warp", "atomic64_buffer", "Windows Server 2025", "The device is lost, in 32-bit programs only", kServer2022 + 1, 0, 32},
};
}
System thisSystem() { return {windowsBuild(), (int)sizeof(void*) * 8}; }
std::string knownFault(const std::string& test, const std::string& api, const Driver& d, const System& s, bool failed) {
    for (auto& f : kFaults) {
        if (test != f.test || api != f.api || d.kind != f.driver || (f.bits && f.bits != s.bits)) continue;
        if (f.sometimes && !failed) continue;                     // passing once does not mean that it was fixed
        if ((f.firstBuild && s.windowsBuild < f.firstBuild) || (f.lastBuild && s.windowsBuild > f.lastBuild)) continue;
        return std::string(f.why) + " (seen with " + f.seen + ")";
    }
    return "";
}
