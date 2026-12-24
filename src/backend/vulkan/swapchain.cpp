#include "backend/vulkan/swapchain.h"
#include <SDL3/SDL_video.h>

static bool shown(VkResult r) { return r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR; }

Swapchain::Swapchain(Vk& vk, Env& base, const Img& scene, void* win, bool vsync) : vk_(vk), base_(base), scene_(scene), win_(win) {
    auto m = modes(); mode_ = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync) for (auto want : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR}) if (std::count(m.begin(), m.end(), want)) { mode_ = want; break; }
    try { create(mode_); } catch (...) { drop(); throw; }
}
Swapchain::~Swapchain() { drop(); }
std::vector<VkPresentModeKHR> Swapchain::modes() const {
    uint32_t n; VK(vkGetPhysicalDeviceSurfacePresentModesKHR(vk_.pd, vk_.surf, &n, nullptr)); std::vector<VkPresentModeKHR> m(n);
    VK(vkGetPhysicalDeviceSurfacePresentModesKHR(vk_.pd, vk_.surf, &n, m.data())); return m;
}
void Swapchain::drop() {
    if (*vk_.hung) return;
    for (auto s : done_) vkDestroySemaphore(vk_.dev, s, nullptr);
    done_.clear(); if (sc_) vkDestroySwapchainKHR(vk_.dev, sc_, nullptr); sc_ = {};
}
void Swapchain::create(VkPresentModeKHR m, VkSwapchainCreateFlagsKHR flags) {
    vk_.idle(); stale_ = true;
    VkSurfaceCapabilitiesKHR c; VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk_.pd, vk_.surf, &c));
    ext_ = c.currentExtent;
    if (ext_.width == ~0u) {                             // Wayland: the swapchain decides the size, so follow the window
        int w = 0, h = 0; SDL_GetWindowSizeInPixels((SDL_Window*)win_, &w, &h);
        ext_ = {std::clamp((uint32_t)std::max(w, 0), c.minImageExtent.width, c.maxImageExtent.width), std::clamp((uint32_t)std::max(h, 0), c.minImageExtent.height, c.maxImageExtent.height)};
    }
    if (!ext_.width || !ext_.height) return;             // minimized
    uint32_t n; VK(vkGetPhysicalDeviceSurfaceFormatsKHR(vk_.pd, vk_.surf, &n, nullptr)); std::vector<VkSurfaceFormatKHR> f(n); VK(vkGetPhysicalDeviceSurfaceFormatsKHR(vk_.pd, vk_.surf, &n, f.data()));
    auto pick = f.at(0); for (auto& x : f) if (x.format == VK_FORMAT_B8G8R8A8_UNORM || x.format == VK_FORMAT_R8G8B8A8_UNORM) { pick = x; break; }
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, nullptr, flags, vk_.surf}; ci.minImageCount = std::max(3u, c.minImageCount); if (c.maxImageCount) ci.minImageCount = std::min(ci.minImageCount, c.maxImageCount);
    ci.imageFormat = pick.format; ci.imageColorSpace = pick.colorSpace; ci.imageExtent = ext_; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT; ci.preTransform = c.currentTransform;
    ci.compositeAlpha = c.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR; ci.presentMode = m; ci.clipped = VK_TRUE; ci.oldSwapchain = sc_;
    VkSwapchainKHR s; VK(vkCreateSwapchainKHR(vk_.dev, &ci, nullptr, &s)); drop(); sc_ = s;
    VK(vkGetSwapchainImagesKHR(vk_.dev, sc_, &n, nullptr)); images_.resize(n); VK(vkGetSwapchainImagesKHR(vk_.dev, sc_, &n, images_.data()));
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; for (uint32_t i = 0; i < n; i++) { VkSemaphore x; VK(vkCreateSemaphore(vk_.dev, &si, nullptr, &x)); done_.push_back(x); }
    stale_ = false;
}
bool Swapchain::acquire(VkSemaphore s, uint32_t& idx) {
    if (stale_) create(mode_);
    if (stale_) return false;
    VkResult r = vkAcquireNextImageKHR(vk_.dev, sc_, 1000000000ull, s, VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { stale_ = true; return false; }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) return false;
    if (r != VK_SUBOPTIMAL_KHR) VK(r);
    return true;
}
void Swapchain::blit(VkCommandBuffer c, uint32_t idx) {
    Img s; s.i = images_[idx]; s.a = VK_IMAGE_ASPECT_COLOR_BIT;
    Env::trans(c, s, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    int W = (int)ext_.width, H = (int)ext_.height, w = std::min(W, H * kW / kH), h = std::min(H, W * kH / kW), x = (W - w) / 2, y = (H - h) / 2;
    if (w < W || h < H) { VkClearColorValue k{{0, 0, 0, 1}}; auto r = s.range(); vkCmdClearColorImage(c, s.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &k, 1, &r); Env::bar(c); }
    if (w > 0 && h > 0) {
        VkImageBlit b{{1, 0, 0, 1}, {{0, 0, 0}, {kW, kH, 1}}, {1, 0, 0, 1}, {{x, y, 0}, {x + w, y + h, 1}}};
        vkCmdBlitImage(c, scene_.i, VK_IMAGE_LAYOUT_GENERAL, s.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
    }
    Env::trans(c, s, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}
void Swapchain::present(uint32_t idx) {
    VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &done_[idx], 1, &sc_, &idx, nullptr}; VkResult r = vkQueuePresentKHR(vk_.q, &p);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) stale_ = true; else VK(r);
}
void Swapchain::abandon(VkSemaphore s) {
    stale_ = true; VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &s, &w};
    vkQueueSubmit(vk_.q, 1, &i, VK_NULL_HANDLE);         // consume the pending signal so the semaphore can be reused
}
VkResult Swapchain::presentOne(const void* next) {
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore a; VK(vkCreateSemaphore(vk_.dev, &si, nullptr, &a));
    uint32_t idx = 0; VkResult r = vkAcquireNextImageKHR(vk_.dev, sc_, 2000000000ull, a, VK_NULL_HANDLE, &idx);
    if (shown(r)) {
        VkCommandBuffer c = base_.cmd(); VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c, &b)); blit(c, idx); VK(vkEndCommandBuffer(c));
        VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &a, &w, 1, &c, 1, &done_[idx]}; VK(vkQueueSubmit(vk_.q, 1, &s, VK_NULL_HANDLE));
        VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, next, 1, &done_[idx], 1, &sc_, &idx, nullptr}; r = vkQueuePresentKHR(vk_.q, &p);
        vk_.idle(); base_.free(c);
    }
    vkDestroySemaphore(vk_.dev, a, nullptr); return r;
}
std::vector<std::string> Swapchain::cycleModes() {
    std::vector<std::string> err;
    for (auto m : modes()) {
        if (m > VK_PRESENT_MODE_FIFO_RELAXED_KHR) continue;
        create(m); if (stale_) { err.push_back("window has no size"); break; }
        if (VkResult r = presentOne(nullptr); !shown(r)) err.push_back(strf("mode %d: presenting returned %d", m, r));
    }
    create(mode_); return err;
}
void Swapchain::session(VkSwapchainCreateFlagsKHR flags, const std::function<void(VkSwapchainKHR, const Present&)>& fn) {
    create(VK_PRESENT_MODE_FIFO_KHR, flags); if (stale_) throw std::runtime_error("window has no size");
    stale_ = true;                                       // whatever happens, the game continues on a fresh swapchain
    fn(sc_, [this](const void* n) { return presentOne(n); });
}
void Swapchain::surfaceCaps(void* next) {
    if (!vkGetPhysicalDeviceSurfaceCapabilities2KHR) throw SkipTest("needs VK_KHR_get_surface_capabilities2");
    VkPhysicalDeviceSurfaceInfo2KHR i{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR, nullptr, vk_.surf}; VkSurfaceCapabilities2KHR c{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR, next}; VK(vkGetPhysicalDeviceSurfaceCapabilities2KHR(vk_.pd, &i, &c));
}
