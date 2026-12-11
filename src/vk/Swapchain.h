#pragma once

// mc::vk::Swapchain — the images we render into and hand to the window system.
//
// The swapchain owns a small ring of images (usually 2-4). Each frame we
// *acquire* one (the presentation engine tells us which one is free), render
// into it, and *present* it. The images themselves belong to the swapchain;
// we only create views onto them.
//
// A swapchain is tied to the surface size: when the window is resized it
// becomes out of date and has to be recreated (passing the old one in lets the
// driver reuse resources and keep presenting smoothly).

#include "vk/Device.h"
#include "vk/DeviceHandle.h"
#include "vk/Image.h"
#include "vk/Sync.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace mc::vk {

struct SwapchainConfig
{
    // Size of the window's drawable area in pixels. Only used if the surface
    // doesn't dictate the size itself (e.g. on Wayland).
    VkExtent2D framebufferExtent{};

    // true: FIFO (wait for vblank, no tearing, always supported).
    // false: MAILBOX if available (low latency, no tearing), else IMMEDIATE.
    bool vsync = true;
};

class Swapchain
{
public:
    Swapchain(const Device& device, VkSurfaceKHR surface, const SwapchainConfig& config,
              VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE);
    ~Swapchain();

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;
    Swapchain(Swapchain&& other) noexcept;
    Swapchain& operator=(Swapchain&& other) noexcept;

    VkSwapchainKHR handle() const { return m_swapchain; }
    VkFormat format() const { return m_format; }
    VkExtent2D extent() const { return m_extent; }
    uint32_t imageCount() const { return static_cast<uint32_t>(m_images.size()); }

    VkImage image(uint32_t index) const { return m_images[index]; }
    VkImageView imageView(uint32_t index) const { return m_imageViews[index].handle(); }

    // Signaled when rendering into image `index` is done; presentation waits on it.
    //
    // Why per *image* and not per frame in flight: vkQueuePresentKHR waits on
    // this semaphore, and there is no fence telling us when that wait has
    // happened. Only when the same image is acquired again do we know its
    // previous presentation (and with it the semaphore wait) is finished.
    VkSemaphore renderFinished(uint32_t index) const { return m_renderFinished[index].handle(); }

private:
    void destroy() noexcept;

    VkDevice m_device = VK_NULL_HANDLE;
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    VkExtent2D m_extent{};

    std::vector<VkImage> m_images;          // owned by the swapchain
    std::vector<ImageView> m_imageViews;
    std::vector<Semaphore> m_renderFinished;
};

} // namespace mc::vk
