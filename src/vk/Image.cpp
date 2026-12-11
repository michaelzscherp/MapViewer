#include "vk/Image.h"

#include "vk/VkCheck.h"

#include <vulkan/vk_enum_string_helper.h>

#include <format>
#include <stdexcept>
#include <string>

namespace mc::vk {

ImageView createImageView(VkDevice device, VkImage image, VkFormat format, VkImageAspectFlags aspect)
{
    const VkImageViewCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        // components: identity swizzle (zero-initialized)
        .subresourceRange = {
            .aspectMask = aspect,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    VkImageView view = VK_NULL_HANDLE;
    VK_CHECK(vkCreateImageView(device, &info, nullptr, &view));
    return ImageView(device, view);
}

bool supportsLinearFiltering(VkPhysicalDevice physicalDevice, VkFormat format)
{
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &properties);
    return properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
}

uint32_t bytesPerTexel(VkFormat format)
{
    switch (format) {
    case VK_FORMAT_R8_UNORM:
        return 1;
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_UNORM:
    case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_R32_SFLOAT:
        return 4;
    case VK_FORMAT_R32G32_SFLOAT:
        return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT:
        return 16;
    default:
        throw std::invalid_argument(std::string("bytesPerTexel: unhandled format ")
                                    + string_VkFormat(format));
    }
}

Image::Image(const Device& device, const ImageDesc& desc)
    : m_format(desc.format), m_extent(desc.extent)
{
    const VkDevice dev = device.handle();

    const uint32_t maxSize = device.physicalDevice().properties.limits.maxImageDimension2D;
    if (desc.extent.width > maxSize || desc.extent.height > maxSize) {
        throw std::runtime_error(std::format("Image {}x{} exceeds maxImageDimension2D ({})",
                                             desc.extent.width, desc.extent.height, maxSize));
    }

    const VkImageCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = desc.format,
        .extent = {desc.extent.width, desc.extent.height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,          // GPU-friendly, not CPU-addressable
        .usage = desc.usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,  // contents undefined until written
    };
    VkImage image = VK_NULL_HANDLE;
    VK_CHECK(vkCreateImage(dev, &info, nullptr, &image));
    m_image = ImageHandle(dev, image);

    // Same pattern as buffers: query requirements, allocate, bind.
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(dev, image, &requirements);
    m_memory = allocateMemory(dev, device.physicalDevice().handle, requirements,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkBindImageMemory(dev, image, m_memory.handle(), 0));

    m_view = createImageView(dev, image, desc.format, desc.aspect);
}

Sampler createSampler(VkDevice device, const SamplerDesc& desc)
{
    const VkSamplerCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = desc.filter,   // zoomed in: one texel covers many pixels
        .minFilter = desc.filter,   // zoomed out: many texels per pixel (aliases without mips)
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = desc.addressMode,
        .addressModeV = desc.addressMode,
        .addressModeW = desc.addressMode,
        .anisotropyEnable = VK_FALSE,   // would need the samplerAnisotropy feature
        .maxLod = VK_LOD_CLAMP_NONE,
    };
    VkSampler sampler = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSampler(device, &info, nullptr, &sampler));
    return Sampler(device, sampler);
}

} // namespace mc::vk
