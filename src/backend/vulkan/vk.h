// Vulkan context, per-test resource environment and test definitions.
#pragma once
#include "backend/backend.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <atomic>
#include <map>
#include <mutex>
#include "platform.h"
#include <memory>
#include <set>
#include <thread>
#include <volk.h>

const std::vector<uint32_t>& spv(const std::string& name);   // generated
struct VkError : std::runtime_error { VkResult r; VkError(VkResult r, const std::string& w); };
VkResult vkck(VkResult r, const char* what);                  // throws VkError / DeviceLost on failure
#define VK(x) vkck((x), #x)
std::string strf(const char* fmt, ...) PRINTF_LIKE(1, 2);

struct FeatureStruct { const char* name; VkStructureType st; size_t size; const char* ext; int core; std::vector<std::pair<const char*, size_t>> bits; };

struct TestDef;
using Tests = std::vector<TestDef>;
// Owns the API handles. A base class, so they are released even when Vk's constructor throws.
struct VkHandles {
    VkInstance inst{}; VkDevice dev{}; VkSurfaceKHR surf{}; VkDebugUtilsMessengerEXT dbg{}; bool ownsInstance = true;
    std::shared_ptr<std::atomic<bool>> hung = std::make_shared<std::atomic<bool>>(false);   // shared with side devices; once set, GPU objects are abandoned
    std::atomic<int> valErrors{0}; std::string valFirst; std::mutex valLock;   // written by the validation callback, from any thread
    VkHandles() = default; VkHandles(const VkHandles&) = delete; ~VkHandles();
};
struct Vk : VkHandles {
    Options opt;
    VkPhysicalDevice pd{}; VkQueue q{}; uint32_t qf = 0; VkQueue q2{};
    VkQueue qc{}, qt{}; uint32_t cf = ~0u, tf = ~0u;         // queues of separate compute and transfer families, if the GPU has them
    VkPhysicalDeviceProperties props{}; VkPhysicalDeviceMemoryProperties mem{};
    VkQueueFamilyProperties qprops{};
    std::set<std::string> exts, allExts, feats, allFeats;     // enabled / reported
    Vk(const Options&, void* win, const Tests&);
    Vk(const Vk& parent, const Tests&, const std::vector<std::string>& extra);   // side device: the parent's features plus `extra`
    // Queues must not be used by two threads at once; everything that can run during --stability submits through these.
    std::unique_lock<std::mutex> lock(VkQueue x) const { return std::unique_lock(qm_[x == q ? 0 : x == q2 ? 1 : x == qc ? 2 : 3]); }
    VkResult submit(VkQueue x, uint32_t n, const VkSubmitInfo* i, VkFence f) const { auto l = lock(x); return vkQueueSubmit(x, n, i, f); }
    VkResult submit(VkQueue x, const VkSubmitInfo& i, VkFence f = VK_NULL_HANDLE) const { return submit(x, 1, &i, f); }
    void idle() const;                                   // like vkDeviceWaitIdle, but gives up after --gpu-timeout
    void wait(VkFence) const;                            // throws DeviceHung on timeout
    double ticksToUs(uint64_t a, uint64_t b) const { uint32_t n = qprops.timestampValidBits; return double((b - a) & (n >= 64 ? ~0ull : (1ull << n) - 1)) * props.limits.timestampPeriod / 1000; }
    template <class T> T propsOf(VkStructureType st) const { T p{}; p.sType = st; VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &p}; vkGetPhysicalDeviceProperties2(pd, &p2); return p; }
    VkFormatFeatureFlags fmt(VkFormat f) const { VkFormatProperties p; vkGetPhysicalDeviceFormatProperties(pd, f, &p); return p.optimalTilingFeatures; }
    uint32_t memType(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer = 0) const;
    // "" if available. Forms: featureBit, VK_ext_name, api:1.N, wsi, queue:compute, queue:transfer
    std::string missing(const std::string& need) const;
private:
    mutable std::mutex qm_[4];
    void createDevice(const Tests&, const std::vector<std::string>& extra);
};
struct Buf { VkBuffer b{}; VkDeviceMemory m{}; VkDeviceSize size = 0; void* map = nullptr; VkDeviceAddress addr = 0; };
struct ImgDesc {
    VkFormat f = VK_FORMAT_R8G8B8A8_UNORM; uint32_t w = 64, h = 64, d = 1, layers = 1, mips = 1;
    VkSampleCountFlagBits s = VK_SAMPLE_COUNT_1_BIT; VkImageUsageFlags usage = 0; VkImageCreateFlags flags = 0;
    VkImageViewType view = VK_IMAGE_VIEW_TYPE_MAX_ENUM; const void* next = nullptr; const void* viewNext = nullptr; bool general = true;
};
struct Img { VkImage i{}; VkImageView v{}; VkDeviceMemory m{}; ImgDesc d; VkImageAspectFlags a = 0; VkImageSubresourceRange range() const { return {a, 0, d.mips, 0, d.layers}; } };
struct PC { float t = 0, x = 0, y = 0, z = 0; uint32_t a = 0, b = 0, c = 0, d = 0; float v[4] = {}; VkDeviceAddress p[4] = {}; };
struct Write { uint32_t binding; VkDescriptorType type; VkDescriptorBufferInfo buf{}; VkDescriptorImageInfo img{}; VkBufferView tex{}; const void* next = nullptr; std::vector<VkDescriptorImageInfo> imgs{}; std::vector<VkDescriptorBufferInfo> bufs{}; std::shared_ptr<void> keep{};   // keep: owns what `next` points to
    uint32_t count() const { return (uint32_t)std::max<size_t>(1, std::max(imgs.size(), bufs.size())); } };
Write sb(uint32_t b, const Buf&); Write ub(uint32_t b, const Buf&);
Write tx(uint32_t b, const Img&, VkSampler); Write si(uint32_t b, const Img&);
struct Set { VkDescriptorSetLayout l{}; VkDescriptorSet s{}; VkPipelineLayout pl{}; };
struct CS { VkPipeline p{}; Set s; };
struct Spec { std::vector<uint32_t> v; };      // constant_id 0..n-1

// Graphics pipeline description with sane defaults; tests tweak members directly.
struct GP {
    std::vector<std::pair<VkShaderStageFlagBits, std::string>> st;
    std::vector<VkVertexInputBindingDescription> vb; std::vector<VkVertexInputAttributeDescription> va; const void* viNext = nullptr; const void* vpNext = nullptr;
    VkPrimitiveTopology topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; VkBool32 restart = 0; uint32_t patch = 3;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    std::vector<VkPipelineColorBlendAttachmentState> blend;
    std::vector<VkDynamicState> dyn{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    std::vector<VkFormat> fmts{VK_FORMAT_R8G8B8A8_UNORM}; VkFormat df = VK_FORMAT_UNDEFINED, sf = VK_FORMAT_UNDEFINED;
    uint32_t views = 1, viewMask = 0, subpass = 0; VkRenderPass rp{}; VkPipelineLayout pl{}; const void* next = nullptr; VkPipelineCreateFlags flags = 0; Spec spec;
    GP(); GP(std::string vs, std::string fs, VkPipelineLayout l) : GP() { st = {{VK_SHADER_STAGE_VERTEX_BIT, vs}, {VK_SHADER_STAGE_FRAGMENT_BIT, fs}}; pl = l; }
    void alpha(VkBlendFactor s, VkBlendFactor d, VkBlendOp op = VK_BLEND_OP_ADD);
};

// Everything a test creates goes through Env and is destroyed with it.
struct Wsi;
class Env {
    std::unique_ptr<Vk> sideVk_; std::unique_ptr<Env> side_;    // destroyed after this Env's own objects
    std::vector<std::function<void()>> del_; std::string err_; size_t cmds_ = 0; bool shared_;
public:
    Vk& vk; VkDevice dev; VkQueue queue; VkCommandPool pool{}; bool inject = false; std::shared_ptr<Witness> seen = std::make_shared<Witness>(); Wsi* wsi = nullptr; VkRenderingFlags rflags = 0;
    std::function<void(VkCommandBuffer, float)> frame;   // recorded once per game frame, and once before each check
    std::function<void(float)> step;                     // CPU work / own submits, once per game frame
    std::function<void()> check;                         // inspects results produced at t = 0
    const Img* view = nullptr; Img viewImg; Buf viewBuf; int viewLayer = 0;   // what the in-game core displays
    explicit Env(Vk&, VkQueue only = VK_NULL_HANDLE, uint32_t family = ~0u); ~Env();   // only: used by one stress thread, which waits for its own work
    Env(const Env&) = delete;
    void openSide(const Tests&, const std::vector<std::string>& features);
    Env& side() { return *side_; }                       // the test's own device, when TestDef::side is set
    size_t live() const { return del_.size() + cmds_; }  // objects owned; must not grow from frame to frame
    void defer(std::function<void()> f) { del_.push_back(std::move(f)); }
    void show(const Img& i, int layer = 0) { viewImg = i; view = &viewImg; viewLayer = layer; }
    void show(const Buf& b) { viewBuf = b; }             // 64x64 RGBA8
    // --- resources ---
    Buf buf(VkDeviceSize, const void* data = nullptr, VkBufferUsageFlags extra = 0, const void* next = nullptr);
    template <class T> Buf bufv(const std::vector<T>& v, VkBufferUsageFlags extra = 0) { return buf(v.size() * sizeof(T), v.data(), extra); }
    Buf vram(VkDeviceSize);                              // device-local, not mapped
    Buf out() { Buf b = buf(64 * 64 * 4); show(b); return b; }
    Img img(ImgDesc = {});
    Img target() { Img i = img(); show(i); return i; }
    VkImageView viewOf(const Img&, VkImageViewType, VkImageSubresourceRange, VkFormat = VK_FORMAT_UNDEFINED, VkComponentMapping = {});
    void upload(const Img&, const void*, size_t, uint32_t mip = 0, uint32_t layer = 0);
    VkSampler sampler(VkFilter = VK_FILTER_NEAREST, VkSamplerAddressMode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, std::function<void(VkSamplerCreateInfo&)> = {});
    VkShaderModule module(const std::string&);
    Set set(const std::vector<Write>&, VkDescriptorSetLayoutCreateFlags = 0);
    VkPipelineLayout layout(std::vector<VkDescriptorSetLayout> = {}, VkPipelineLayoutCreateFlags = 0);
    VkPipeline comp(const std::string&, VkPipelineLayout, const Spec& = {}, const void* next = nullptr, const void* stageNext = nullptr, VkPipelineShaderStageCreateFlags = 0);
    CS cs(const std::string&, const std::vector<Write>&, const Spec& = {});
    VkPipeline gfx(GP&);
    VkQueryPool queries(VkQueryType, uint32_t n, VkQueryPipelineStatisticFlags = 0, const void* next = nullptr);
    // --- commands ---
    VkCommandBuffer cmd(VkCommandBufferLevel = VK_COMMAND_BUFFER_LEVEL_PRIMARY);
    void free(VkCommandBuffer c) { vkFreeCommandBuffers(dev, pool, 1, &c); cmds_--; }
    void run(const std::function<void(VkCommandBuffer)>&);
    void submit(VkCommandBuffer, const void* next = nullptr);   // submit and wait
    void wait(VkFence f) { vk.wait(f); }
    static void bar(VkCommandBuffer);                    // full memory barrier, host included
    static void trans(VkCommandBuffer, const Img&, VkImageLayout from, VkImageLayout to);
    void go(VkCommandBuffer, const CS&, uint32_t x, uint32_t y = 1, uint32_t z = 1, const PC& = {});
    void pc(VkCommandBuffer, VkPipelineLayout, const PC&);
    void begin(VkCommandBuffer, const Img& color, std::array<float, 4> clear = {0, 0, 0, 1}, const Img* depth = nullptr, float cd = 1, uint32_t cs = 0, const Img* resolve = nullptr);
    void end(VkCommandBuffer c) { vkCmdEndRendering(c); }
    static void viewport(VkCommandBuffer, uint32_t w, uint32_t h);
    void bind(VkCommandBuffer, VkPipeline, const Set* = nullptr, VkPipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS);
    // --- observations. All of them are corrupted by --inject-fail, so checks must go through these ---
    std::vector<uint32_t> px(const Img&, uint32_t mip = 0, uint32_t layer = 0);
    template <class T> std::vector<T> data(const Buf& b) { std::vector<T> v(b.size / sizeof(T)); std::memcpy(v.data(), b.map, v.size() * sizeof(T)); corrupt(v.data(), v.size() * sizeof(T)); seen->sawData(v.data(), sizeof(T), v.size()); return v; }
    template <class T> T obs(T v) { corrupt(&v, sizeof v); return v; }
    bool obs(bool v) { return v != inject; }
    void corrupt(void*, size_t) const;
    void expect(bool ok, const std::string& msg) { if (!ok && err_.empty()) { err_ = msg; seen->failed(); } }
    template <class A, class B> void eq(const A& got, B want, const char* what) { bool ok = got == (A)want; if constexpr (std::is_same_v<A, uint32_t>) seen->checked(got, (A)want, ok, false); if (!ok) expect(false, strf("%s: got %llu, expected %llu", what, (unsigned long long)got, (unsigned long long)want)); }
    void near(const uint32_t& got, std::array<int, 4> want, const char* what, int tol = 3);
    void grid(const Buf&, const std::function<uint32_t(uint32_t)>&, const char* what);   // 64x64 u32 buffer
    static void pause(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
    void raise();                                        // throw the first failed expectation, if any
    void verify();                                       // run frame(0) + check, throw on mismatch
};
constexpr uint32_t rgba(int r, int g, int b, int a = 255) { return (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | (uint32_t)a << 24; }
inline int at(int x, int y, int w = 64) { return y * w + x; }

// need: required on the main device. side: features enabled only on a private device for this test,
// because enabling them for the whole game would slow it down or change how other tests behave.
struct TestDef { int sector; const char *id, *name; std::vector<std::string> need, covers; std::function<void(Env&)> fn; std::vector<std::string> side = {}; };
// Suites register themselves: a new tests/*.cpp file needs no change anywhere else.
struct Suite { int sector; void (*fill)(Tests&); static std::vector<Suite>& all() { static std::vector<Suite> v; return v; } Suite(int s, void (*f)(Tests&)) : sector(s), fill(f) { all().push_back(*this); } };
#define SUITE(N) static void suite##N(Tests&); static const Suite reg##N{N, suite##N}; static void suite##N(Tests& T)
// What presentation tests may do with the window. Implemented by Swapchain.
struct Wsi {
    virtual ~Wsi() = default;
    using Present = std::function<VkResult(const void* next)>;            // acquires, draws and presents one image
    virtual std::vector<std::string> cycleModes() = 0;                    // error strings; empty on success
    virtual void session(VkSwapchainCreateFlagsKHR, const std::function<void(VkSwapchainKHR, const Present&)>&) = 0;   // temporary FIFO swapchain
    virtual void surfaceCaps(void* next) = 0;                             // vkGetPhysicalDeviceSurfaceCapabilities2KHR
};
