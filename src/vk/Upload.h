#pragma once

// Simple, *blocking* GPU uploads — good enough for loading data at startup.
// Later this becomes asynchronous (dedicated transfer queue, timeline
// semaphores), so loading large rasters doesn't stall rendering.

#include "vk/Buffer.h"
#include "vk/Device.h"
#include "vk/Image.h"

#include <cstddef>
#include <functional>
#include <span>

namespace mc::vk {

// Records commands via `record` into a one-time command buffer, submits them
// to the graphics queue and waits until they are finished.
void submitAndWait(const Device& device, const std::function<void(VkCommandBuffer)>& record);

// Copies `data` into a (typically DEVICE_LOCAL) buffer through a temporary
// host-visible staging buffer. dst must have TRANSFER_DST usage.
//
// dstStage/dstAccess: how the buffer is used afterwards, e.g.
//   VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT / VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT
// A barrier makes the copied data visible to that later use.
void uploadToBuffer(const Device& device, const Buffer& dst, std::span<const std::byte> data,
                    VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

// Copies tightly packed texel data (row after row, width * height texels in the
// image's format) into the whole image and leaves it in SHADER_READ_ONLY_OPTIMAL,
// ready to be sampled in fragment shaders. dst must have TRANSFER_DST | SAMPLED usage.
void uploadToImage(const Device& device, const Image& dst, std::span<const std::byte> data);

} // namespace mc::vk
