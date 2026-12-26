// Stand-alone program: VK_KHR_shader_float_controls2 on NVIDIA (RTX 3050 Laptop GPU, drivers 610.91 and 621.47).
//
// A compute shader calculates (x + 2^24) - 2^24 for x = 0 ... 4095 in 32-bit floats. x + 2^24 cannot hold an odd x, so the
// result must be rounded to a neighbouring even number. FPFastMathMode None forbids the compiler to reorder or simplify the
// two operations, but NVIDIA returns x itself for the two decorated shaders. Only the default mode works. Three shaders ask for this:
//   decorated    both operations are decorated with FPFastMathMode None
//   default mode the entry point has the execution mode FPFastMathDefault None instead
//   from buffer  like "decorated", but 2^24 is read from a buffer, so the compiler cannot know the value
//
// Build:  cl /std:c++17 /O2 /EHsc /I"%VULKAN_SDK%\Include" vk_float_controls2.cpp
//         c++ -std=c++17 -O2 vk_float_controls2.cpp -o vk_float_controls2
// Run:    vk_float_controls2 [part of the GPU's name]     exit code 0: correct, 1: wrong results, 2: could not run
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
static const uint32_t kDecorated[] = {
    0x07230203, 0x00010600, 0x00070000, 0x00000019, 0x00000000, 0x00020011, 0x00000001, 0x00020011, 0x0000178d, 0x0007000a,
    0x5f565053, 0x5f52484b, 0x616f6c66, 0x6f635f74, 0x6f72746e, 0x0032736c, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000005, 0x00000001, 0x6e69616d, 0x00000000, 0x00000002, 0x00000003, 0x00060010, 0x00000001, 0x00000011, 0x00000040,
    0x00000001, 0x00000001, 0x00040047, 0x00000002, 0x0000000b, 0x0000001c, 0x00040047, 0x00000004, 0x00000006, 0x00000004,
    0x00050048, 0x00000005, 0x00000000, 0x00000023, 0x00000000, 0x00030047, 0x00000005, 0x00000002, 0x00040047, 0x00000003,
    0x00000022, 0x00000000, 0x00040047, 0x00000003, 0x00000021, 0x00000000, 0x00040047, 0x00000006, 0x00000028, 0x00000000,
    0x00040047, 0x00000007, 0x00000028, 0x00000000, 0x00020013, 0x00000008, 0x00030021, 0x00000009, 0x00000008, 0x00040015,
    0x0000000a, 0x00000020, 0x00000000, 0x00030016, 0x0000000b, 0x00000020, 0x00040017, 0x0000000c, 0x0000000a, 0x00000003,
    0x0004002b, 0x0000000a, 0x0000000d, 0x00000000, 0x0004002b, 0x0000000a, 0x0000000e, 0x00001000, 0x0004002b, 0x0000000b,
    0x0000000f, 0x4b800000, 0x0003001d, 0x00000004, 0x0000000a, 0x0003001e, 0x00000005, 0x00000004, 0x00040020, 0x00000010,
    0x0000000c, 0x00000005, 0x00040020, 0x00000011, 0x0000000c, 0x0000000a, 0x00040020, 0x00000012, 0x00000001, 0x0000000c,
    0x0004003b, 0x00000012, 0x00000002, 0x00000001, 0x0004003b, 0x00000010, 0x00000003, 0x0000000c, 0x00050036, 0x00000008,
    0x00000001, 0x00000000, 0x00000009, 0x000200f8, 0x00000013, 0x0004003d, 0x0000000c, 0x00000014, 0x00000002, 0x00050051,
    0x0000000a, 0x00000015, 0x00000014, 0x00000000, 0x00040070, 0x0000000b, 0x00000016, 0x00000015, 0x00050081, 0x0000000b,
    0x00000006, 0x00000016, 0x0000000f, 0x00050083, 0x0000000b, 0x00000007, 0x00000006, 0x0000000f, 0x0004006d, 0x0000000a,
    0x00000017, 0x00000007, 0x00060041, 0x00000011, 0x00000018, 0x00000003, 0x0000000d, 0x00000015, 0x0003003e, 0x00000018,
    0x00000017, 0x000100fd, 0x00010038,
};
static const uint32_t kDefaultMode[] = {
    0x07230203, 0x00010600, 0x00070000, 0x00000019, 0x00000000, 0x00020011, 0x00000001, 0x00020011, 0x0000178d, 0x0007000a,
    0x5f565053, 0x5f52484b, 0x616f6c66, 0x6f635f74, 0x6f72746e, 0x0032736c, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000005, 0x00000001, 0x6e69616d, 0x00000000, 0x00000002, 0x00000003, 0x00060010, 0x00000001, 0x00000011, 0x00000040,
    0x00000001, 0x00000001, 0x0005014b, 0x00000001, 0x0000178c, 0x00000004, 0x00000005, 0x00040047, 0x00000002, 0x0000000b,
    0x0000001c, 0x00040047, 0x00000006, 0x00000006, 0x00000004, 0x00050048, 0x00000007, 0x00000000, 0x00000023, 0x00000000,
    0x00030047, 0x00000007, 0x00000002, 0x00040047, 0x00000003, 0x00000022, 0x00000000, 0x00040047, 0x00000003, 0x00000021,
    0x00000000, 0x00020013, 0x00000008, 0x00030021, 0x00000009, 0x00000008, 0x00040015, 0x0000000a, 0x00000020, 0x00000000,
    0x00030016, 0x00000004, 0x00000020, 0x00040017, 0x0000000b, 0x0000000a, 0x00000003, 0x0004002b, 0x0000000a, 0x00000005,
    0x00000000, 0x0004002b, 0x0000000a, 0x0000000c, 0x00001000, 0x0004002b, 0x00000004, 0x0000000d, 0x4b800000, 0x0003001d,
    0x00000006, 0x0000000a, 0x0003001e, 0x00000007, 0x00000006, 0x00040020, 0x0000000e, 0x0000000c, 0x00000007, 0x00040020,
    0x0000000f, 0x0000000c, 0x0000000a, 0x00040020, 0x00000010, 0x00000001, 0x0000000b, 0x0004003b, 0x00000010, 0x00000002,
    0x00000001, 0x0004003b, 0x0000000e, 0x00000003, 0x0000000c, 0x00050036, 0x00000008, 0x00000001, 0x00000000, 0x00000009,
    0x000200f8, 0x00000011, 0x0004003d, 0x0000000b, 0x00000012, 0x00000002, 0x00050051, 0x0000000a, 0x00000013, 0x00000012,
    0x00000000, 0x00040070, 0x00000004, 0x00000014, 0x00000013, 0x00050081, 0x00000004, 0x00000015, 0x00000014, 0x0000000d,
    0x00050083, 0x00000004, 0x00000016, 0x00000015, 0x0000000d, 0x0004006d, 0x0000000a, 0x00000017, 0x00000016, 0x00060041,
    0x0000000f, 0x00000018, 0x00000003, 0x00000005, 0x00000013, 0x0003003e, 0x00000018, 0x00000017, 0x000100fd, 0x00010038,
};
static const uint32_t kFromBuffer[] = {
    0x07230203, 0x00010600, 0x00070000, 0x0000001c, 0x00000000, 0x00020011, 0x00000001, 0x00020011, 0x0000178d, 0x0007000a,
    0x5f565053, 0x5f52484b, 0x616f6c66, 0x6f635f74, 0x6f72746e, 0x0032736c, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000005, 0x00000001, 0x6e69616d, 0x00000000, 0x00000002, 0x00000003, 0x00060010, 0x00000001, 0x00000011, 0x00000040,
    0x00000001, 0x00000001, 0x00040047, 0x00000002, 0x0000000b, 0x0000001c, 0x00040047, 0x00000004, 0x00000006, 0x00000004,
    0x00050048, 0x00000005, 0x00000000, 0x00000023, 0x00000000, 0x00030047, 0x00000005, 0x00000002, 0x00040047, 0x00000003,
    0x00000022, 0x00000000, 0x00040047, 0x00000003, 0x00000021, 0x00000000, 0x00040047, 0x00000006, 0x00000028, 0x00000000,
    0x00040047, 0x00000007, 0x00000028, 0x00000000, 0x00020013, 0x00000008, 0x00030021, 0x00000009, 0x00000008, 0x00040015,
    0x0000000a, 0x00000020, 0x00000000, 0x00030016, 0x0000000b, 0x00000020, 0x00040017, 0x0000000c, 0x0000000a, 0x00000003,
    0x0004002b, 0x0000000a, 0x0000000d, 0x00000000, 0x0004002b, 0x0000000a, 0x0000000e, 0x00001000, 0x0004002b, 0x0000000b,
    0x0000000f, 0x4b800000, 0x0003001d, 0x00000004, 0x0000000a, 0x0003001e, 0x00000005, 0x00000004, 0x00040020, 0x00000010,
    0x0000000c, 0x00000005, 0x00040020, 0x00000011, 0x0000000c, 0x0000000a, 0x00040020, 0x00000012, 0x00000001, 0x0000000c,
    0x0004003b, 0x00000012, 0x00000002, 0x00000001, 0x0004003b, 0x00000010, 0x00000003, 0x0000000c, 0x00050036, 0x00000008,
    0x00000001, 0x00000000, 0x00000009, 0x000200f8, 0x00000013, 0x0004003d, 0x0000000c, 0x00000014, 0x00000002, 0x00050051,
    0x0000000a, 0x00000015, 0x00000014, 0x00000000, 0x00040070, 0x0000000b, 0x00000016, 0x00000015, 0x00060041, 0x00000011,
    0x00000017, 0x00000003, 0x0000000d, 0x0000000e, 0x0004003d, 0x0000000a, 0x00000018, 0x00000017, 0x0004007c, 0x0000000b,
    0x00000019, 0x00000018, 0x00050081, 0x0000000b, 0x00000006, 0x00000016, 0x00000019, 0x00050083, 0x0000000b, 0x00000007,
    0x00000006, 0x00000019, 0x0004006d, 0x0000000a, 0x0000001a, 0x00000007, 0x00060041, 0x00000011, 0x0000001b, 0x00000003,
    0x0000000d, 0x00000015, 0x0003003e, 0x0000001b, 0x0000001a, 0x000100fd, 0x00010038,
};
static int run(const std::string& want) {
    VkPhysicalDeviceShaderFloatControls2FeaturesKHR f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT_CONTROLS_2_FEATURES_KHR}; Gpu g(want, VK_KHR_SHADER_FLOAT_CONTROLS_2_EXTENSION_NAME, &f, &f.shaderFloatControls2);
    const struct { const char* name; const uint32_t* code; size_t size; } shaders[] = {{"decorated", kDecorated, sizeof kDecorated}, {"default mode", kDefaultMode, sizeof kDefaultMode}, {"from buffer", kFromBuffer, sizeof kFromBuffer}};
    const uint32_t N = 4096; bool ok = true; std::printf("%-14s %14s   %s\n", "Shader", "Wrong values", "First wrong value");
    for (auto& s : shaders) {
        Buffer b(g, (N + 1) * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT); const float big = 16777216; std::memcpy(b.data + N, &big, 4); VkDescriptorBufferInfo bi{b.b, 0, VK_WHOLE_SIZE};
        Compute c(g, s.code, s.size, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bi, nullptr); submit(g, [&](VkCommandBuffer k) { c.dispatch(k, N / 64, 1); barrier(k); });
        // Vulkan allows rounding to nearest (ties to even) or towards zero, so an odd x may become either even neighbour.
        uint32_t wrong = 0, first = 0; for (uint32_t x = 0; x < N; x++) { uint32_t v = b.data[x]; if (!(x & 1 ? v == x - 1 || v == x + 1 : v == x) && !wrong++) first = x; }
        std::printf("%-14s %6u of %u   ", s.name, wrong, N); if (wrong) std::printf("x = %u: got %u, expected %u or %u\n", first, b.data[first], first & ~1u, (first + 1) & ~1u); else std::printf("-\n"); ok &= !wrong;
    }
    return ok ? 0 : 1;
}
int main(int argc, char** argv) {
    std::string want = argc > 1 ? argv[1] : ""; for (auto& c : want) c = (char)std::tolower((unsigned char)c);
    try { int r = run(want); std::printf("\n%s\n", r ? "WRONG RESULTS" : "All results are correct."); return r; } catch (std::exception& x) { std::printf("%s\n", x.what()); return 2; }
}
