// Window presentation: swapchain lifetime, resizing, and the operations presentation tests need.
#pragma once
#include "backend/vulkan/vk.h"

class Swapchain final : public Wsi {
public:
    Swapchain(Vk&, Env& base, const Img& scene, void* window, bool vsync);
    ~Swapchain() override;
    Swapchain(const Swapchain&) = delete;
    bool uncapped() const { return mode_ == VK_PRESENT_MODE_IMMEDIATE_KHR || mode_ == VK_PRESENT_MODE_MAILBOX_KHR; }
    void invalidate() { stale_ = true; }                 // recreate before the next frame
    bool acquire(VkSemaphore, uint32_t& idx);            // false: draw this frame without presenting
    void blit(VkCommandBuffer, uint32_t idx);            // scene to swapchain image, keeping the aspect ratio
    VkSemaphore done(uint32_t idx) const { return done_[idx]; }
    void present(uint32_t idx);
    void abandon(VkSemaphore acquired);                  // an acquired image will not be presented
    std::vector<std::string> cycleModes() override;
    void session(VkSwapchainCreateFlagsKHR, const std::function<void(VkSwapchainKHR, const Present&)>&) override;
    void surfaceCaps(void* next) override;
private:
    std::vector<VkPresentModeKHR> modes() const;
    void create(VkPresentModeKHR, VkSwapchainCreateFlagsKHR = 0);
    void drop();
    VkResult presentOne(const void* next);
    Vk& vk_; Env& base_; Img scene_; void* win_;
    VkSwapchainKHR sc_{}; std::vector<VkImage> images_; std::vector<VkSemaphore> done_; VkExtent2D ext_{}; VkPresentModeKHR mode_{}; bool stale_ = false;
};
