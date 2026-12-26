// Stand-alone program: VK_EXT_image_sliced_view_of_3d on NVIDIA (RTX 3050 Laptop GPU, drivers 610.91 and 621.47).
//
// A compute shader writes to slice 0 of a storage view of a 64 x 64 x 4 RGBA8 image. The view starts at slice sliceOffset
// and has sliceCount slices, so the pixels must appear in slice sliceOffset of the image. On NVIDIA they appear in the wrong
// places, partly in other slices, for views of 1 or 2 slices; views of 3 or 4 slices are correct. Each pixel holds its own
// coordinates, which shows where it should have been. All the numbers fit a driver that takes the block depth of the memory
// layout from sliceCount (rounded up to a power of two) instead of from the depth of the image.
// The first line uses a normal view of the whole image, for comparison.
//
// Build:  cl /std:c++17 /O2 /EHsc /I"%VULKAN_SDK%\Include" vk_sliced_3d_view.cpp
//         c++ -std=c++17 -O2 vk_sliced_3d_view.cpp -o vk_sliced_3d_view
// Run:    vk_sliced_3d_view [part of the GPU's name]     exit code 0: correct, 1: wrong results, 2: could not run
// Set VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation to run it with the validation layer.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

// The Vulkan loader is opened at run time, so that no import library is needed.
#define GLOBAL_FUNCTIONS(X) X(vkCreateInstance)
#define FUNCTIONS(X) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceQueue) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) X(vkCreateImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkAllocateMemory) X(vkMapMemory) X(vkCreateShaderModule) \
    X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateComputePipelines) X(vkCreateDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
    X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) \
    X(vkCmdDispatch) X(vkCmdClearColorImage) X(vkCmdCopyImageToBuffer) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkDestroyBuffer) X(vkDestroyImage) X(vkDestroyImageView) X(vkFreeMemory) \
    X(vkDestroyShaderModule) X(vkDestroyDescriptorSetLayout) X(vkDestroyPipelineLayout) X(vkDestroyPipeline) X(vkDestroyDescriptorPool) X(vkDestroyCommandPool) X(vkDestroyDevice) X(vkDestroyInstance)
#define DECLARE(f) static PFN_##f f;
GLOBAL_FUNCTIONS(DECLARE) FUNCTIONS(DECLARE)

static void check(VkResult r, const char* what) { if (r != VK_SUCCESS) throw std::runtime_error(std::string(what) + " returned " + std::to_string((int)r)); }
#define VK(x) check((x), #x)

struct Gpu {
    VkInstance inst{}; VkPhysicalDevice pd{}; VkDevice dev{}; VkQueue q{}; uint32_t family = 0;
    // Takes the first GPU whose name contains `want`, and enables one extension with one feature structure.
    Gpu(const std::string& want, const char* extension, void* feature, const VkBool32* supported) {
#ifdef _WIN32
        HMODULE lib = LoadLibraryA("vulkan-1.dll"); auto get = lib ? (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(lib, "vkGetInstanceProcAddr") : nullptr;
#else
        void* lib = dlopen("libvulkan.so.1", RTLD_NOW); auto get = lib ? (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr") : nullptr;
#endif
        if (!get) throw std::runtime_error("the Vulkan loader was not found");
        vkCreateInstance = (PFN_vkCreateInstance)get(nullptr, "vkCreateInstance");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_3; VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ii.pApplicationInfo = &app; VK(vkCreateInstance(&ii, nullptr, &inst));
#define LOAD(f) f = (PFN_##f)get(inst, #f); if (!f) throw std::runtime_error("missing function " #f);
        FUNCTIONS(LOAD)
        uint32_t n = 0; VK(vkEnumeratePhysicalDevices(inst, &n, nullptr)); std::vector<VkPhysicalDevice> all(n); VK(vkEnumeratePhysicalDevices(inst, &n, all.data()));
        VkPhysicalDeviceDriverProperties dp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES}; VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &dp, {}};
        for (auto d : all) { vkGetPhysicalDeviceProperties2(d, &p); std::string name = p.properties.deviceName; for (auto& c : name) c = (char)std::tolower((unsigned char)c); if (name.find(want) != name.npos) { pd = d; break; } }
        if (!pd) throw std::runtime_error("no GPU with that name");
        std::printf("%s, %s %s, Vulkan %u.%u.%u\n\n", p.properties.deviceName, dp.driverName, dp.driverInfo, VK_API_VERSION_MAJOR(p.properties.apiVersion), VK_API_VERSION_MINOR(p.properties.apiVersion), VK_API_VERSION_PATCH(p.properties.apiVersion));
        VK(vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, nullptr)); std::vector<VkExtensionProperties> ex(n); VK(vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, ex.data())); bool has = false; for (auto& e : ex) has |= !std::strcmp(e.extensionName, extension);
        VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, feature, {}}; if (has) vkGetPhysicalDeviceFeatures2(pd, &f); if (!has || !*supported) throw std::runtime_error(std::string("this driver does not support ") + extension);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &n, nullptr); std::vector<VkQueueFamilyProperties> qf(n); vkGetPhysicalDeviceQueueFamilyProperties(pd, &n, qf.data()); while (family < n && !(qf[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) family++; if (family == n) throw std::runtime_error("no compute queue");
        float one = 1; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &one}; VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, feature}; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.enabledExtensionCount = 1; di.ppEnabledExtensionNames = &extension; VK(vkCreateDevice(pd, &di, nullptr, &dev)); vkGetDeviceQueue(dev, family, 0, &q);
    }
    ~Gpu() { if (dev) vkDestroyDevice(dev, nullptr); if (inst) vkDestroyInstance(inst, nullptr); }
    VkDeviceMemory memory(const VkMemoryRequirements& r, VkMemoryPropertyFlags want) {
        VkPhysicalDeviceMemoryProperties m; vkGetPhysicalDeviceMemoryProperties(pd, &m);
        for (uint32_t i = 0; i < m.memoryTypeCount; i++) if (r.memoryTypeBits >> i & 1 && (m.memoryTypes[i].propertyFlags & want) == want) { VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, i}; VkDeviceMemory x; VK(vkAllocateMemory(dev, &a, nullptr, &x)); return x; }
        throw std::runtime_error("no suitable memory type");
    }
};
struct Buffer {   // visible to the CPU
    Gpu& g; VkBuffer b{}; VkDeviceMemory m{}; uint32_t* data{};
    Buffer(Gpu& g, VkDeviceSize size, VkBufferUsageFlags usage) : g(g) {
        VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; c.size = size; c.usage = usage; VK(vkCreateBuffer(g.dev, &c, nullptr, &b)); VkMemoryRequirements r; vkGetBufferMemoryRequirements(g.dev, b, &r);
        m = g.memory(r, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT); VK(vkBindBufferMemory(g.dev, b, m, 0)); void* p; VK(vkMapMemory(g.dev, m, 0, VK_WHOLE_SIZE, 0, &p)); std::memset(p, 0xee, (size_t)size); data = (uint32_t*)p;
    }
    ~Buffer() { vkDestroyBuffer(g.dev, b, nullptr); vkFreeMemory(g.dev, m, nullptr); }
};
struct Compute {   // one compute shader with one descriptor at binding 0
    Gpu& g; VkShaderModule sm{}; VkDescriptorSetLayout dl{}; VkPipelineLayout pl{}; VkPipeline p{}; VkDescriptorPool dp{}; VkDescriptorSet ds{};
    Compute(Gpu& g, const uint32_t* code, size_t size, VkDescriptorType type, const VkDescriptorBufferInfo* bi, const VkDescriptorImageInfo* ii) : g(g) {
        VkShaderModuleCreateInfo s{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, size, code}; VK(vkCreateShaderModule(g.dev, &s, nullptr, &sm));
        VkDescriptorSetLayoutBinding b{0, type, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}; VkDescriptorSetLayoutCreateInfo l{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 1, &b}; VK(vkCreateDescriptorSetLayout(g.dev, &l, nullptr, &dl));
        VkPipelineLayoutCreateInfo k{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; k.setLayoutCount = 1; k.pSetLayouts = &dl; VK(vkCreatePipelineLayout(g.dev, &k, nullptr, &pl));
        VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; c.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, sm, "main", nullptr}; c.layout = pl; VK(vkCreateComputePipelines(g.dev, VK_NULL_HANDLE, 1, &c, nullptr, &p));
        VkDescriptorPoolSize z{type, 1}; VkDescriptorPoolCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1, 1, &z}; VK(vkCreateDescriptorPool(g.dev, &d, nullptr, &dp));
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, dp, 1, &dl}; VK(vkAllocateDescriptorSets(g.dev, &a, &ds));
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 0, 0, 1, type, ii, bi, nullptr}; vkUpdateDescriptorSets(g.dev, 1, &w, 0, nullptr);
    }
    ~Compute() { vkDestroyDescriptorPool(g.dev, dp, nullptr); vkDestroyPipeline(g.dev, p, nullptr); vkDestroyPipelineLayout(g.dev, pl, nullptr); vkDestroyDescriptorSetLayout(g.dev, dl, nullptr); vkDestroyShaderModule(g.dev, sm, nullptr); }
    void dispatch(VkCommandBuffer c, uint32_t x, uint32_t y) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, nullptr); vkCmdDispatch(c, x, y, 1); }
};
static void barrier(VkCommandBuffer c) {   // everything before is visible to everything after, the CPU included
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
}
template <class F> static void submit(Gpu& g, F record) {
    VkCommandPool cp; VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, g.family}; VK(vkCreateCommandPool(g.dev, &pi, nullptr, &cp)); VkCommandBuffer c; VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}; VK(vkAllocateCommandBuffers(g.dev, &a, &c));
    VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c, &b)); record(c); VK(vkEndCommandBuffer(c)); VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO}; s.commandBufferCount = 1; s.pCommandBuffers = &c; VK(vkQueueSubmit(g.q, 1, &s, VK_NULL_HANDLE)); VK(vkQueueWaitIdle(g.q)); vkDestroyCommandPool(g.dev, cp, nullptr);
}
static const uint32_t kShader[] = {
    0x07230203, 0x00010600, 0x000d000b, 0x0000002e, 0x00000000, 0x00020011, 0x00000001, 0x0006000b, 0x00000001, 0x4c534c47,
    0x6474732e, 0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f, 0x00000005, 0x00000004, 0x6e69616d,
    0x00000000, 0x0000000d, 0x00000015, 0x00060010, 0x00000004, 0x00000011, 0x00000008, 0x00000008, 0x00000001, 0x00030003,
    0x00000002, 0x000001cc, 0x000a0004, 0x475f4c47, 0x4c474f4f, 0x70635f45, 0x74735f70, 0x5f656c79, 0x656e696c, 0x7269645f,
    0x69746365, 0x00006576, 0x00080004, 0x475f4c47, 0x4c474f4f, 0x6e695f45, 0x64756c63, 0x69645f65, 0x74636572, 0x00657669,
    0x00040005, 0x00000004, 0x6e69616d, 0x00000000, 0x00030005, 0x00000009, 0x00000070, 0x00080005, 0x0000000d, 0x475f6c67,
    0x61626f6c, 0x766e496c, 0x7461636f, 0x496e6f69, 0x00000044, 0x00030005, 0x00000015, 0x00006d69, 0x00040047, 0x0000000d,
    0x0000000b, 0x0000001c, 0x00030047, 0x00000015, 0x00000019, 0x00040047, 0x00000015, 0x00000021, 0x00000000, 0x00040047,
    0x00000015, 0x00000022, 0x00000000, 0x00020013, 0x00000002, 0x00030021, 0x00000003, 0x00000002, 0x00040015, 0x00000006,
    0x00000020, 0x00000001, 0x00040017, 0x00000007, 0x00000006, 0x00000002, 0x00040020, 0x00000008, 0x00000007, 0x00000007,
    0x00040015, 0x0000000a, 0x00000020, 0x00000000, 0x00040017, 0x0000000b, 0x0000000a, 0x00000003, 0x00040020, 0x0000000c,
    0x00000001, 0x0000000b, 0x0004003b, 0x0000000c, 0x0000000d, 0x00000001, 0x00040017, 0x0000000e, 0x0000000a, 0x00000002,
    0x00030016, 0x00000012, 0x00000020, 0x00090019, 0x00000013, 0x00000012, 0x00000002, 0x00000000, 0x00000000, 0x00000000,
    0x00000002, 0x00000004, 0x00040020, 0x00000014, 0x00000000, 0x00000013, 0x0004003b, 0x00000014, 0x00000015, 0x00000000,
    0x0004002b, 0x00000006, 0x00000018, 0x00000000, 0x00040017, 0x00000019, 0x00000006, 0x00000003, 0x0004002b, 0x0000000a,
    0x0000001d, 0x00000000, 0x00040020, 0x0000001e, 0x00000007, 0x00000006, 0x0004002b, 0x0000000a, 0x00000022, 0x00000001,
    0x0004002b, 0x00000012, 0x00000026, 0x429a0000, 0x0004002b, 0x00000012, 0x00000027, 0x437f0000, 0x00040017, 0x00000028,
    0x00000012, 0x00000004, 0x0004002b, 0x0000000a, 0x0000002c, 0x00000008, 0x0006002c, 0x0000000b, 0x0000002d, 0x0000002c,
    0x0000002c, 0x00000022, 0x00050036, 0x00000002, 0x00000004, 0x00000000, 0x00000003, 0x000200f8, 0x00000005, 0x0004003b,
    0x00000008, 0x00000009, 0x00000007, 0x0004003d, 0x0000000b, 0x0000000f, 0x0000000d, 0x0007004f, 0x0000000e, 0x00000010,
    0x0000000f, 0x0000000f, 0x00000000, 0x00000001, 0x0004007c, 0x00000007, 0x00000011, 0x00000010, 0x0003003e, 0x00000009,
    0x00000011, 0x0004003d, 0x00000013, 0x00000016, 0x00000015, 0x0004003d, 0x00000007, 0x00000017, 0x00000009, 0x00050051,
    0x00000006, 0x0000001a, 0x00000017, 0x00000000, 0x00050051, 0x00000006, 0x0000001b, 0x00000017, 0x00000001, 0x00060050,
    0x00000019, 0x0000001c, 0x0000001a, 0x0000001b, 0x00000018, 0x00050041, 0x0000001e, 0x0000001f, 0x00000009, 0x0000001d,
    0x0004003d, 0x00000006, 0x00000020, 0x0000001f, 0x0004006f, 0x00000012, 0x00000021, 0x00000020, 0x00050041, 0x0000001e,
    0x00000023, 0x00000009, 0x00000022, 0x0004003d, 0x00000006, 0x00000024, 0x00000023, 0x0004006f, 0x00000012, 0x00000025,
    0x00000024, 0x00070050, 0x00000028, 0x00000029, 0x00000021, 0x00000025, 0x00000026, 0x00000027, 0x00070050, 0x00000028,
    0x0000002a, 0x00000027, 0x00000027, 0x00000027, 0x00000027, 0x00050088, 0x00000028, 0x0000002b, 0x00000029, 0x0000002a,
    0x00040063, 0x00000016, 0x0000001c, 0x0000002b, 0x000100fd, 0x00010038,
};
// The shader above, in GLSL:
//   layout(local_size_x = 8, local_size_y = 8) in;
//   layout(binding = 0, rgba8) uniform writeonly image3D im;
//   void main() { ivec2 p = ivec2(gl_GlobalInvocationID.xy); imageStore(im, ivec3(p, 0), vec4(p.x, p.y, 77, 255) / 255.0); }
static int run(const std::string& want) {
    VkPhysicalDeviceImageSlicedViewOf3DFeaturesEXT f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_SLICED_VIEW_OF_3D_FEATURES_EXT}; Gpu g(want, VK_EXT_IMAGE_SLICED_VIEW_OF_3D_EXTENSION_NAME, &f, &f.imageSlicedViewOf3D);
    const uint32_t W = 64, D = 4, N = W * W; bool ok = true; std::printf("%-22s %14s %14s   %s\n", "View", "Wrong pixels", "Other slices", "First wrong pixel");
    const struct { bool sliced; uint32_t offset, count; } views[] = {{false, 0, D}, {true, 0, D}, {true, 0, 1}, {true, 1, 1}, {true, 2, 1}, {true, 3, 1}, {true, 0, 2}, {true, 2, 2}, {true, 1, 3}};
    for (auto& v : views) {
        VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ic.imageType = VK_IMAGE_TYPE_3D; ic.format = VK_FORMAT_R8G8B8A8_UNORM; ic.extent = {W, W, D}; ic.mipLevels = ic.arrayLayers = 1; ic.samples = VK_SAMPLE_COUNT_1_BIT; ic.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkImage im; VK(vkCreateImage(g.dev, &ic, nullptr, &im)); VkMemoryRequirements r; vkGetImageMemoryRequirements(g.dev, im, &r); VkDeviceMemory m = g.memory(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT); VK(vkBindImageMemory(g.dev, im, m, 0));
        const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; VkImageViewSlicedCreateInfoEXT sl{VK_STRUCTURE_TYPE_IMAGE_VIEW_SLICED_CREATE_INFO_EXT, nullptr, v.offset, v.count}; VkImageViewUsageCreateInfo vu{VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, v.sliced ? &sl : nullptr, VK_IMAGE_USAGE_STORAGE_BIT};
        VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &vu}; vc.image = im; vc.viewType = VK_IMAGE_VIEW_TYPE_3D; vc.format = ic.format; vc.subresourceRange = all; VkImageView iv; VK(vkCreateImageView(g.dev, &vc, nullptr, &iv));
        {
            VkDescriptorImageInfo ii{VK_NULL_HANDLE, iv, VK_IMAGE_LAYOUT_GENERAL}; Compute c(g, kShader, sizeof kShader, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, nullptr, &ii); Buffer b(g, N * D * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
            submit(g, [&](VkCommandBuffer k) {
                VkImageMemoryBarrier t{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; t.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; t.newLayout = VK_IMAGE_LAYOUT_GENERAL; t.srcQueueFamilyIndex = t.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; t.image = im; t.subresourceRange = all;
                vkCmdPipelineBarrier(k, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &t); VkClearColorValue zero{}; vkCmdClearColorImage(k, im, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all); barrier(k);
                c.dispatch(k, W / 8, W / 8); barrier(k); VkBufferImageCopy y{}; y.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; y.imageExtent = ic.extent; vkCmdCopyImageToBuffer(k, im, VK_IMAGE_LAYOUT_GENERAL, b.b, 1, &y); barrier(k);
            });
            uint32_t wrong = 0, first = 0, others = 0; for (uint32_t i = 0; i < N * D; i++) { uint32_t p = i % N, e = 255u << 24 | 77u << 16 | (p / W) << 8 | p % W; if (i / N != v.offset) others += b.data[i] != 0; else if (b.data[i] != e && !wrong++) first = p; }
            char name[40]; if (v.sliced) std::snprintf(name, sizeof name, "offset %u, count %u", v.offset, v.count); else std::snprintf(name, sizeof name, "whole image"); std::printf("%-22s %6u of %u %14u   ", name, wrong, N, others);
            if (wrong) { uint32_t x = b.data[v.offset * N + first]; if (x) std::printf("(%u, %u) holds the pixel written to (%u, %u)\n", first % W, first / W, x & 255, x >> 8 & 255); else std::printf("(%u, %u) was not written\n", first % W, first / W); } else std::printf("-\n");
            ok &= !wrong && !others;
        }
        vkDestroyImageView(g.dev, iv, nullptr); vkDestroyImage(g.dev, im, nullptr); vkFreeMemory(g.dev, m, nullptr);
    }
    return ok ? 0 : 1;
}
int main(int argc, char** argv) {
    std::string want = argc > 1 ? argv[1] : ""; for (auto& c : want) c = (char)std::tolower((unsigned char)c);
    try { int r = run(want); std::printf("\n%s\n", r ? "WRONG RESULTS" : "All results are correct."); return r; } catch (std::exception& x) { std::printf("%s\n", x.what()); return 2; }
}
