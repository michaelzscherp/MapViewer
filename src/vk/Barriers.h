#pragma once

// Helpers for synchronization2 pipeline barriers.
//
// A barrier says: "work in srcStage doing srcAccess must be finished and its
// writes made available, before work in dstStage doing dstAccess starts".
// Image barriers can additionally change the image layout in between.
//
// These helpers only remove the struct boilerplate; every stage/access mask is
// still given explicitly at the call site, so the synchronization stays visible.

#include <vulkan/vulkan.h>

#include <cstdint>

namespace mc::vk {

struct ImageTransition
{
    VkImage image = VK_NULL_HANDLE;
    VkImageLayout oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;   // UNDEFINED = discard contents
    VkImageLayout newLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags2 srcStage = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 srcAccess = VK_ACCESS_2_NONE;
    VkPipelineStageFlags2 dstStage = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 dstAccess = VK_ACCESS_2_NONE;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t mipLevels = VK_REMAINING_MIP_LEVELS;

    // Queue family ownership transfer (EXCLUSIVE resources used by queues of
    // different families). IGNORED = no transfer. Otherwise the *same*
    // barrier (families, layouts) is recorded twice: as "release" on a queue
    // of srcQueueFamily, then as "acquire" on a queue of dstQueueFamily —
    // ordered by a semaphore. On release the dst stage/access are ignored, on
    // acquire the src access is.
    uint32_t srcQueueFamily = VK_QUEUE_FAMILY_IGNORED;
    uint32_t dstQueueFamily = VK_QUEUE_FAMILY_IGNORED;
};

// Records one image memory barrier (all array layers, mip levels 0..mipLevels).
void transitionImage(VkCommandBuffer cmd, const ImageTransition& transition);

// Records one buffer memory barrier for the whole buffer.
void bufferBarrier(VkCommandBuffer cmd, VkBuffer buffer,
                   VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                   VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

} // namespace mc::vk
