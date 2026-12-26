// Instance/device creation: enables every feature bit of the extensions we test.
#include <cctype>
#include "backend/vulkan/vk.h"
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstdarg>
#include <cstddef>
#include <memory>
#include "features_gen.inc"

std::string strf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); std::vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
static const char* rname(VkResult r) {
#define R(x) case x: return #x;
    switch (r) { R(VK_NOT_READY) R(VK_TIMEOUT) R(VK_INCOMPLETE) R(VK_ERROR_OUT_OF_HOST_MEMORY) R(VK_ERROR_OUT_OF_DEVICE_MEMORY) R(VK_ERROR_INITIALIZATION_FAILED) R(VK_ERROR_DEVICE_LOST) R(VK_ERROR_MEMORY_MAP_FAILED)
        R(VK_ERROR_LAYER_NOT_PRESENT) R(VK_ERROR_EXTENSION_NOT_PRESENT) R(VK_ERROR_FEATURE_NOT_PRESENT) R(VK_ERROR_INCOMPATIBLE_DRIVER) R(VK_ERROR_FORMAT_NOT_SUPPORTED) R(VK_ERROR_SURFACE_LOST_KHR) R(VK_ERROR_OUT_OF_DATE_KHR) R(VK_ERROR_UNKNOWN)
        default: return "VkResult"; }
}
VkError::VkError(VkResult r, const std::string& w) : std::runtime_error(strf("%s (%d) from %.160s", rname(r), r, w.c_str())), r(r) {}
VkResult vkck(VkResult r, const char* w) {
    if (r == VK_ERROR_DEVICE_LOST) throw DeviceLost(VkError(r, w).what());
    if (r < 0) throw VkError(r, w);
    return r;
}
// Extensions that others need but no test names.
static const std::pair<const char*, const char*> kDeps[] = {{"VK_KHR_acceleration_structure", "VK_KHR_deferred_host_operations"}, {"VK_EXT_graphics_pipeline_library", "VK_KHR_pipeline_library"}};
static bool neverEnabled(const std::string& s) { return s == "protectedMemory" || s == "pipelineProtectedAccess" || s.find("CaptureReplay") != s.npos || s.find("MultiDevice") != s.npos; }
// Extensions behind a requirement; none for core features. A name can belong to several extensions
// (meshShader is in the NV and the EXT one), and old extensions also reuse names that are now core.
static const std::set<std::string>& extsOf(const std::string& n) {
    static const auto m = [] {
        std::map<std::string, std::set<std::string>> r; std::set<std::string> core;
        for (auto& f : kFeatureStructs) for (auto& b : f.bits) if (*f.ext) r[b.first].insert(f.ext); else core.insert(b.first);
        for (auto& c : core) r[c].clear();
        for (auto& e : kDeviceExts) r[e.first] = {e.first};
        return r;
    }();
    static const std::set<std::string> none; auto i = m.find(n); return i == m.end() ? none : i->second;
}
static void addExts(std::set<std::string>& s, const std::string& need) { for (auto& e : extsOf(need)) { s.insert(e); for (auto& [x, d] : kDeps) if (e == x) s.insert(d); } }

static VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void* u) {
    auto& v = *(VkHandles*)u; { std::lock_guard l(v.valLock); if (!v.valErrors++) v.valFirst = d->pMessage; }
    std::fprintf(stderr, "VALIDATION: %s\n", d->pMessage); return VK_FALSE;
}
Vk::Vk(const Options& o, void* win, const Tests& tests) {
    opt = o;
    if (volkInitialize() != VK_SUCCESS) throw Unsupported("no Vulkan driver is installed");
    if (vkEnumerateInstanceVersion == nullptr) throw Unsupported("the installed Vulkan loader is older than 1.1");
    std::vector<const char*> ie, layers;
    if (win) { Uint32 n; auto e = SDL_Vulkan_GetInstanceExtensions(&n); ie.assign(e, e + n);
        uint32_t k; vkEnumerateInstanceExtensionProperties(nullptr, &k, nullptr); std::vector<VkExtensionProperties> x(k); vkEnumerateInstanceExtensionProperties(nullptr, &k, x.data());
        for (auto want : {"VK_KHR_get_surface_capabilities2", "VK_KHR_surface_maintenance1", "VK_EXT_surface_maintenance1"}) for (auto& i : x) if (!std::strcmp(i.extensionName, want)) ie.push_back(want);
    }
    if (o.validate) {
        uint32_t n; vkEnumerateInstanceLayerProperties(&n, nullptr); std::vector<VkLayerProperties> l(n); vkEnumerateInstanceLayerProperties(&n, l.data());
        if (std::none_of(l.begin(), l.end(), [](auto& x) { return !std::strcmp(x.layerName, "VK_LAYER_KHRONOS_validation"); })) throw std::runtime_error("--validate needs the vulkan-validation-layers package");
        layers.push_back("VK_LAYER_KHRONOS_validation"); ie.push_back("VK_EXT_debug_utils");
    }
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.pApplicationName = "spacepixel"; ai.apiVersion = VK_API_VERSION_1_4;
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ii.pApplicationInfo = &ai;
    ii.enabledExtensionCount = (uint32_t)ie.size(); ii.ppEnabledExtensionNames = ie.data(); ii.enabledLayerCount = (uint32_t)layers.size(); ii.ppEnabledLayerNames = layers.data();
    VkResult made = vkCreateInstance(&ii, nullptr, &inst); if (made == VK_ERROR_INCOMPATIBLE_DRIVER) throw Unsupported("no Vulkan driver is installed");
    VK(made); volkLoadInstance(inst);
    if (o.validate) {
        VkDebugUtilsMessengerCreateInfoEXT d{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        d.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; d.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
        d.pfnUserCallback = onMessage; d.pUserData = static_cast<VkHandles*>(this); VK(vkCreateDebugUtilsMessengerEXT(inst, &d, nullptr, &dbg));
    }
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, nullptr); std::vector<VkPhysicalDevice> pds(n); vkEnumeratePhysicalDevices(inst, &n, pds.data());
    int pick = -1, best = 0; std::string names; std::vector<std::string> list;         // without --device, a discrete GPU wins over an integrated one
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(pds[i], &p); list.push_back(strf("%u: %s%s", i, p.deviceName, p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? kSoftware : "")); names += "\n  " + list.back();
        bool cpu = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU, m;
        if (o.device.empty()) m = !cpu || o.cpuFallback; else if (o.device == "lavapipe") m = cpu; else if (o.device == "intel") m = p.vendorID == 0x8086; else if (o.device.find_first_not_of("0123456789") == std::string::npos) m = o.device == std::to_string(i);
        else { auto low = [](std::string x) { for (auto& c : x) c = (char)std::tolower((unsigned char)c); return x; }; m = low(p.deviceName).find(low(o.device)) != std::string::npos; }
        int rank = o.device.empty() ? (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 5 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 4 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 3 : cpu ? 1 : 2) : 1;
        if (m && rank > best) { pick = (int)i; best = rank; }
    }
    if (pick < 0 || o.devices) throw NoDevice("no matching Vulkan device" + (o.device.empty() ? std::string() : " for --device " + o.device) + "; available:" + (names.empty() ? " none" : names), list);
    pd = pds[pick]; vkGetPhysicalDeviceProperties(pd, &props); vkGetPhysicalDeviceMemoryProperties(pd, &mem);
    if (props.apiVersion < VK_API_VERSION_1_3) throw Unsupported(strf("Vulkan 1.3 or newer is needed; this device has %u.%u", VK_API_VERSION_MAJOR(props.apiVersion), VK_API_VERSION_MINOR(props.apiVersion)));
    if (win && !SDL_Vulkan_CreateSurface((SDL_Window*)win, inst, nullptr, &surf)) throw std::runtime_error(std::string("surface: ") + SDL_GetError());

    vkGetPhysicalDeviceQueueFamilyProperties(pd, &n, nullptr); std::vector<VkQueueFamilyProperties> qs(n); vkGetPhysicalDeviceQueueFamilyProperties(pd, &n, qs.data());
    qf = ~0u; VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    for (uint32_t i = 0; i < n; i++) { VkBool32 pr = VK_TRUE; if (surf) vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, surf, &pr); if ((qs[i].queueFlags & need) == need && pr && qf == ~0u) qf = i; }
    if (qf == ~0u) throw Unsupported(win ? "this GPU cannot draw to a window on this display; use --headless" : "no queue for both graphics and compute");
    qprops = qs[qf];
    for (uint32_t i = 0; i < n; i++) {                   // a compute family without graphics, and a transfer family without either
        auto f = qs[i].queueFlags; if (f & VK_QUEUE_GRAPHICS_BIT || !qs[i].queueCount) continue;
        if (f & VK_QUEUE_COMPUTE_BIT) { if (cf == ~0u) cf = i; } else if (f & VK_QUEUE_TRANSFER_BIT && !(f & ~(VkQueueFlags)(VK_QUEUE_TRANSFER_BIT | VK_QUEUE_SPARSE_BINDING_BIT | VK_QUEUE_PROTECTED_BIT)) && tf == ~0u) tf = i;
    }

    createDevice(tests, {});
}
Vk::Vk(const Vk& p, const Tests& tests, const std::vector<std::string>& extra) {
    inst = p.inst; ownsInstance = false; hung = p.hung; opt = p.opt; pd = p.pd; qf = p.qf; cf = p.cf; tf = p.tf; props = p.props; mem = p.mem; qprops = p.qprops;
    createDevice(tests, extra);
}
void Vk::createDevice(const Tests& tests, const std::vector<std::string>& extra) {
    std::set<std::string> want, sideOnly;                 // the tests decide which extensions and features are enabled
    if (surf) want.insert("VK_KHR_swapchain");
    for (auto& t : tests) {
        sideOnly.insert(t.side.begin(), t.side.end());
        if (!surf && std::count(t.need.begin(), t.need.end(), "wsi")) continue;
        for (auto& x : t.need) addExts(want, x);
    }
    for (auto& x : extra) { addExts(want, x); sideOnly.erase(x); }
    uint32_t n; vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, nullptr); std::vector<VkExtensionProperties> ep(n); vkEnumerateDeviceExtensionProperties(pd, nullptr, &n, ep.data());
    for (auto& e : ep) allExts.insert(e.extensionName);
    std::vector<const char*> de;
    for (auto& e : want) if (allExts.count(e)) { exts.insert(e); de.push_back(e.c_str()); }
    std::vector<std::unique_ptr<uint64_t[]>> blobs; void* chain = nullptr;
    int minor = VK_API_VERSION_MINOR(props.apiVersion);
    for (auto& f : kFeatureStructs) {
        bool f2 = !std::strcmp(f.name, "VkPhysicalDeviceFeatures2");
        if (f.core ? minor < f.core : !f2 && !allExts.count(f.ext)) continue;
        auto mk = [&] { auto p = std::make_unique<uint64_t[]>(f.size / 8 + 1); ((VkBaseOutStructure*)p.get())->sType = f.st; return p; };
        auto p = mk(); auto q = mk(); auto* b = (VkBaseOutStructure*)p.get();
        if (f2) vkGetPhysicalDeviceFeatures2(pd, (VkPhysicalDeviceFeatures2*)b);
        else { VkPhysicalDeviceFeatures2 h{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, b}; vkGetPhysicalDeviceFeatures2(pd, &h); }
        bool on = f2 || f.core || exts.count(f.ext);
        for (auto& [name, off] : f.bits) {
            if (!*(VkBool32*)((char*)b + off)) continue;
            allFeats.insert(name); std::string s = name;
            if (!on || sideOnly.count(s) || (neverEnabled(s) && !std::count(extra.begin(), extra.end(), s))) continue;
            *(VkBool32*)((char*)q.get() + off) = VK_TRUE; feats.insert(name);
        }
        if (on) { auto* e = (VkBaseOutStructure*)q.get(); e->pNext = (VkBaseOutStructure*)chain; chain = e; blobs.push_back(std::move(q)); }
    }
    float pr[2] = {1, 1}; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex = qf; qi.queueCount = std::min(2u, qprops.queueCount); qi.pQueuePriorities = pr;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, chain}; std::vector<VkDeviceQueueCreateInfo> qis{qi}; for (uint32_t x : {cf, tf}) if (x != ~0u) { qi.queueFamilyIndex = x; qi.queueCount = 1; qis.push_back(qi); }
    uint32_t mainQueues = qis[0].queueCount; di.queueCreateInfoCount = (uint32_t)qis.size(); di.pQueueCreateInfos = qis.data(); di.enabledExtensionCount = (uint32_t)de.size(); di.ppEnabledExtensionNames = de.data();
    VK(vkCreateDevice(pd, &di, nullptr, &dev));   // no volkLoadDevice: its global pointers would serve only one device
    vkGetDeviceQueue(dev, qf, 0, &q); vkGetDeviceQueue(dev, qf, mainQueues - 1, &q2);
    if (cf != ~0u) vkGetDeviceQueue(dev, cf, 0, &qc);
    if (tf != ~0u) vkGetDeviceQueue(dev, tf, 0, &qt);
}
VkHandles::~VkHandles() {
    if (dev && !*hung) vkDestroyDevice(dev, nullptr);      // the messenger is still active, so leaked objects are reported here
    if (dbg) vkDestroyDebugUtilsMessengerEXT(inst, dbg, nullptr);
    if (*hung) return;                                    // destroying a device that never finishes can block forever
    if (surf) vkDestroySurfaceKHR(inst, surf, nullptr);
    if (inst && ownsInstance) vkDestroyInstance(inst, nullptr);
}
void Vk::wait(VkFence f) const {
    if (vkck(vkWaitForFences(dev, 1, &f, VK_TRUE, (uint64_t)(opt.gpuTimeout * 1e9)), "vkWaitForFences") == VK_TIMEOUT) { *hung = true; throw DeviceHung(strf("GPU did not finish within %g s", opt.gpuTimeout)); }
}
void Vk::idle() const {
    if (*hung) throw DeviceHung("GPU is hung");
    for (VkQueue x : {q, q2 == q ? VK_NULL_HANDLE : q2, qc, qt}) {
        if (!x) continue;
        VkFenceCreateInfo ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence f; VK(vkCreateFence(dev, &ci, nullptr, &f));
        try { VK(submit(x, 0, nullptr, f)); wait(f); } catch (DeviceHung&) { throw; } catch (...) { vkDestroyFence(dev, f, nullptr); throw; }
        vkDestroyFence(dev, f, nullptr);
    }
}
uint32_t Vk::memType(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags prefer) const {
    for (auto f : {want | prefer, want}) for (uint32_t i = 0; i < mem.memoryTypeCount; i++) if (bits >> i & 1 && (mem.memoryTypes[i].propertyFlags & f) == f) return i;
    throw std::runtime_error("no suitable memory type");
}
std::string missingSide(const Vk& vk, const std::string& n) { return vk.allFeats.count(n) ? "" : "driver lacks feature " + n; }
std::string Vk::missing(const std::string& n) const {
    if (n == "wsi") return surf ? "" : "needs a window (headless run)";
    if (n == "queue:compute") return qc ? "" : "GPU has no separate compute queue";
    if (n == "queue:transfer") return qt ? "" : "GPU has no separate transfer queue";
    if (n.rfind("api:", 0) == 0) { int m = std::stoi(n.substr(6)); return VK_API_VERSION_MINOR(props.apiVersion) >= (unsigned)m ? "" : "needs Vulkan 1." + n.substr(6); }
    if (n.rfind("VK_", 0) == 0) return exts.count(n) ? "" : "driver lacks extension " + n;
    static const std::set<std::string> known = [] { std::set<std::string> s; for (auto& f : kFeatureStructs) for (auto& b : f.bits) s.insert(b.first); return s; }();
    if (!known.count(n)) throw std::logic_error("unknown requirement '" + n + "' in a test definition");
    if (allFeats.count(n) && !feats.count(n)) throw std::logic_error("the driver supports " + n + ", but it was not enabled");   // our mistake must not look like a skip
    return feats.count(n) ? "" : "driver lacks feature " + n;
}
// Reported by drivers, but nothing a test could check. Listed apart, so that the other lists show only real gaps.
static const std::pair<const char*, const char*> kUntestable[] = {
    {"extendedDynamicState", "part of core Vulkan 1.3, tested there"}, {"extendedDynamicState2", "part of core Vulkan 1.3, tested there"},
    {"VK_EXT_shader_subgroup_vote", "old form of the core subgroup votes, tested there"},
    {"VK_GOOGLE_decorate_string", "notes for shader tools"}, {"VK_GOOGLE_hlsl_functionality1", "notes for shader tools"}, {"VK_GOOGLE_user_type", "notes for shader tools"},
    {"VK_KHR_shader_relaxed_extended_instruction", "debug information in shaders"}, {"shaderRelaxedExtendedInstruction", "debug information in shaders"},
    {"VK_EXT_physical_device_drm", "device numbers for Linux display servers"}, {"VK_EXT_queue_family_foreign", "needs another driver to share with"},
    {"VK_EXT_external_memory_acquire_unmodified", "needs another driver to share with"}};
Coverage buildCoverage(const Vk& vk, const Tests& t) {
    Coverage c; std::set<std::string> have;
    for (auto& d : t) for (auto* v : {&d.need, &d.covers, &d.side}) for (auto& s : *v) if (s != "wsi" && s.rfind("api:", 0) && s.rfind("queue:", 0)) have.insert(s);
    for (auto& [x, d] : kDeps) if (have.count(x) || std::any_of(have.begin(), have.end(), [&, y = x](auto& h) { return extsOf(h).count(y) > 0; })) have.insert(d);
    c.covered.assign(have.begin(), have.end());
    std::set<std::string> coveredExt;
    for (auto& f : kFeatureStructs) for (auto& b : f.bits) if (have.count(b.first)) coveredExt.insert(f.ext);
    auto skip = [&](const std::string& s) { for (auto& [n, why] : kUntestable) if (s == n) { c.untestable.push_back(s + ": " + why); return true; } return false; };
    for (auto& f : vk.allFeats) if (!have.count(f) && !skip(f)) c.uncoveredFeatures.push_back(f);
    for (auto& e : vk.allExts) {
        if (have.count(e) || coveredExt.count(e) || skip(e)) continue;
        const char* pro = ""; for (auto& [n, p] : kDeviceExts) if (e == n) pro = p;
        if (*pro) c.promotedExts.push_back(e + " -> " + pro); else c.uncoveredExts.push_back(e);
    }
    return c;
}
