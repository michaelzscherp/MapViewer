#include "vk/Swapchain.h"

#include "base/Log.h"
#include "vk/VkCheck.h"

#include <vulkan/vk_enum_string_helper.h>

#include <algorithm>
#include <utility>

namespace mc::vk {

namespace {

// Prefer an 8-bit sRGB format: the shader writes *linear* colors and the
// hardware applies the sRGB encoding on write, which is what the display expects.
VkSurfaceFormatKHR chooseSurfaceFormat(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
{
    uint32_t count = 0;
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &count, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(count);
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &count, formats.data()));

    for (VkFormat preferred : {VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB}) {
        for (const VkSurfaceFormatKHR& format : formats) {
            if (format.format == preferred && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return format;
        }
    }
    log::warning("No sRGB surface format available, using {}", string_VkFormat(formats[0].format));
    return formats[0];
}

VkPresentModeKHR choosePresentMode(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface, bool vsync)
{
    // FIFO is the only mode the spec guarantees.
    if (vsync)
        return VK_PRESENT_MODE_FIFO_KHR;

    uint32_t count = 0;
    VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &count, nullptr));
    std::vector<VkPresentModeKHR> modes(count);
    VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &count, modes.data()));

    for (VkPresentModeKHR preferred : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) {
        if (std::ranges::find(modes, preferred) != modes.end())
            return preferred;
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D chooseExtent(const VkSurfaceCapabilitiesKHR& caps, VkExtent2D framebufferExtent)
{
    // 0xFFFFFFFF means "the surface size is determined by the swapchain" (Wayland).
    // Otherwise the surface dictates the size (X11, Windows).
    if (caps.currentExtent.width != UINT32_MAX)
        return caps.currentExtent;

    return VkExtent2D{
        std::clamp(framebufferExtent.width, caps.minImageExtent.width, caps.maxImageExtent.width),
        std::clamp(framebufferExtent.height, caps.minImageExtent.height, caps.maxImageExtent.height),
    };
}

uint32_t chooseImageCount(const VkSurfaceCapabilitiesKHR& caps)
{
    // One more than the minimum, so we don't have to wait for the driver to
    // release an image before we can acquire the next one.
    uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0)   // 0 = no upper limit
        count = std::min(count, caps.maxImageCount);
    return count;
}

} // namespace

Swapchain::Swapchain(const Device& device, VkSurfaceKHR surface, const SwapchainConfig& config,
                     VkSwapchainKHR oldSwapchain)
    : m_device(device.handle())
{
    const VkPhysicalDevice physicalDevice = device.physicalDevice().handle;

    VkSurfaceCapabilitiesKHR caps{};
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &caps));

    const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(physicalDevice, surface);
    const VkPresentModeKHR presentMode = choosePresentMode(physicalDevice, surface, config.vsync);
    m_format = surfaceFormat.format;
    m_extent = chooseExtent(caps, config.framebufferExtent);

    // If graphics and present are different queue families, the images are
    // used by both: CONCURRENT sharing avoids explicit ownership transfers.
    const QueueFamilyIndices& families = device.queueFamilies();
    const uint32_t familyIndices[] = {families.graphics, families.present.value_or(families.graphics)};
    const bool concurrent = familyIndices[0] != familyIndices[1];

    const VkSwapchainCreateInfoKHR info{
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = surface,
        .minImageCount = chooseImageCount(caps),
        .imageFormat = surfaceFormat.format,
        .imageColorSpace = surfaceFormat.colorSpace,
        .imageExtent = m_extent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,   // we render into it
        .imageSharingMode = concurrent ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = concurrent ? 2u : 0u,
        .pQueueFamilyIndices = concurrent ? familyIndices : nullptr,
        .preTransform = caps.currentTransform,                // no rotation
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,  // ignore alpha for window blending
        .presentMode = presentMode,
        .clipped = VK_TRUE,                                  // don't care about obscured pixels
        .oldSwapchain = oldSwapchain,
    };
    VK_CHECK(vkCreateSwapchainKHR(m_device, &info, nullptr, &m_swapchain));

    // The driver may create more images than requested.
    uint32_t count = 0;
    VK_CHECK(vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, nullptr));
    m_images.resize(count);
    VK_CHECK(vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, m_images.data()));

    for (VkImage image : m_images) {
        m_imageViews.push_back(createImageView(m_device, image, m_format));
        m_renderFinished.push_back(createSemaphore(m_device));
    }

    log::info("Swapchain {}x{}, {} images, {}, {}", m_extent.width, m_extent.height, count,
              string_VkFormat(m_format), string_VkPresentModeKHR(presentMode));
}

Swapchain::~Swapchain()
{
    destroy();
}

Swapchain::Swapchain(Swapchain&& other) noexcept
    : m_device(other.m_device)
    , m_swapchain(std::exchange(other.m_swapchain, VK_NULL_HANDLE))
    , m_format(other.m_format)
    , m_extent(other.m_extent)
    , m_images(std::move(other.m_images))
    , m_imageViews(std::move(other.m_imageViews))
    , m_renderFinished(std::move(other.m_renderFinished))
{
}

Swapchain& Swapchain::operator=(Swapchain&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_device = other.m_device;
        m_swapchain = std::exchange(other.m_swapchain, VK_NULL_HANDLE);
        m_format = other.m_format;
        m_extent = other.m_extent;
        m_images = std::move(other.m_images);
        m_imageViews = std::move(other.m_imageViews);
        m_renderFinished = std::move(other.m_renderFinished);
    }
    return *this;
}

void Swapchain::destroy() noexcept
{
    // Views and semaphores first: they refer to the swapchain images.
    m_renderFinished.clear();
    m_imageViews.clear();
    m_images.clear();
    if (m_swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
        m_swapchain = VK_NULL_HANDLE;
    }
}

} // namespace mc::vk
