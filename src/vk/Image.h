#pragma once

// Images, image views and samplers.
//
//   VkImage      the pixel storage. With OPTIMAL tiling the GPU stores texels
//                in a hardware-specific swizzled order (fast 2D locality), which
//                the CPU can't address — uploads therefore go through a buffer
//                and vkCmdCopyBufferToImage, which converts on the fly.
//   VkImageView  how a shader sees the image: which mips/layers, which format
//                interpretation, which aspect (color/depth).
//   VkSampler    how the shader reads it: filtering, addressing at the edges,
//                mip selection. Independent of any image — one sampler can be
//                used with many textures.
//
// An image is always in some *layout* (TRANSFER_DST_OPTIMAL while copying into
// it, SHADER_READ_ONLY_OPTIMAL while sampling, ...); changing it is part of a
// barrier (see vk/Barriers.h).

#include "vk/Device.h"
#include "vk/DeviceHandle.h"
#include "vk/Memory.h"

#include <cstdint>

namespace mc::vk {

using ImageHandle = DeviceHandle<VkImage, vkDestroyImage>;
using ImageView = DeviceHandle<VkImageView, vkDestroyImageView>;
using Sampler = DeviceHandle<VkSampler, vkDestroySampler>;

ImageView createImageView(VkDevice device, VkImage image, VkFormat format,
                          VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT);

// Whether images of `format` (optimal tiling) can be sampled with LINEAR
// filtering. Required for 8-bit formats, *optional* e.g. for 32-bit floats.
bool supportsLinearFiltering(VkPhysicalDevice physicalDevice, VkFormat format);

// Size of one texel in bytes, for the uncompressed formats we use.
// Throws std::invalid_argument for other formats.
uint32_t bytesPerTexel(VkFormat format);

struct ImageDesc
{
    VkExtent2D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
    // e.g. SAMPLED (read in shaders) | TRANSFER_DST (upload target)
    VkImageUsageFlags usage = 0;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
};

// mc::vk::Image — a 2D image (1 mip level, 1 layer) with dedicated
// device-local memory and a default view. Starts in layout UNDEFINED.
class Image
{
public:
    Image() = default;
    Image(const Device& device, const ImageDesc& desc);

    VkImage handle() const { return m_image.handle(); }
    VkImageView view() const { return m_view.handle(); }
    VkFormat format() const { return m_format; }
    VkExtent2D extent() const { return m_extent; }

private:
    // Destroyed in reverse order: view, image, memory.
    DeviceMemory m_memory;
    ImageHandle m_image;
    ImageView m_view;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    VkExtent2D m_extent{};
};

struct SamplerDesc
{
    // NEAREST: blocky texels (shows the data as-is). LINEAR: bilinear blending.
    VkFilter filter = VK_FILTER_LINEAR;
    // CLAMP_TO_EDGE: repeat the border texel outside [0, 1]. REPEAT: tile.
    VkSamplerAddressMode addressMode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
};

Sampler createSampler(VkDevice device, const SamplerDesc& desc);

} // namespace mc::vk
