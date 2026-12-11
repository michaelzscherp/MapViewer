#include "vk/Upload.h"

#include "vk/Barriers.h"
#include "vk/Commands.h"
#include "vk/Sync.h"
#include "vk/VkCheck.h"

#include <cstring>
#include <stdexcept>

namespace mc::vk {

void submitAndWait(const Device& device, const std::function<void(VkCommandBuffer)>& record)
{
    const VkDevice dev = device.handle();

    // A throwaway pool + fence per call: simple, fine for occasional uploads.
    const CommandPool pool = createCommandPool(dev, device.queueFamilies().graphics,
                                               VK_COMMAND_POOL_CREATE_TRANSIENT_BIT);
    const VkCommandBuffer cmd = allocatePrimaryCommandBuffer(dev, pool.handle());
    const Fence fence = createFence(dev, /*signaled=*/false);

    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VK_CHECK(vkBeginCommandBuffer(cmd, &beginInfo));
    record(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));

    const VkCommandBufferSubmitInfo commandInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = cmd,
    };
    const VkSubmitInfo2 submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &commandInfo,
    };
    VK_CHECK(vkQueueSubmit2(device.graphicsQueue(), 1, &submitInfo, fence.handle()));

    const VkFence fenceHandle = fence.handle();
    VK_CHECK(vkWaitForFences(dev, 1, &fenceHandle, VK_TRUE, UINT64_MAX));
    // pool (and with it the command buffer) and fence are destroyed here.
}

void uploadToBuffer(const Device& device, const Buffer& dst, std::span<const std::byte> data,
                    VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
{
    if (data.size() > dst.size())
        throw std::logic_error("uploadToBuffer: data larger than destination buffer");

    // 1. CPU -> staging buffer. HOST_COHERENT: no vkFlushMappedMemoryRanges
    //    needed; vkQueueSubmit makes host writes visible to the GPU.
    const Buffer staging(device, data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    std::memcpy(staging.mapped(), data.data(), data.size());

    // 2. staging -> destination on the GPU.
    submitAndWait(device, [&](VkCommandBuffer cmd) {
        const VkBufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = data.size()};
        vkCmdCopyBuffer(cmd, staging.handle(), dst.handle(), 1, &region);

        // 3. Make the copy visible to later use. Waiting on the fence only
        //    syncs GPU -> CPU; it does *not* make the transfer's writes visible
        //    to e.g. the vertex input stage of a later submission. A barrier
        //    does: its second scope covers all commands later in submission
        //    order on this queue — including later vkQueueSubmit calls.
        bufferBarrier(cmd, dst.handle(),
                      VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      dstStage, dstAccess);
    });
    // staging buffer is destroyed here — safe, because submitAndWait waited.
}

void uploadToImage(const Device& device, const Image& dst, std::span<const std::byte> data)
{
    const VkExtent2D extent = dst.extent();
    const size_t expected = size_t(extent.width) * extent.height * bytesPerTexel(dst.format());
    if (data.size() != expected)
        throw std::logic_error("uploadToImage: data size doesn't match image extent/format");

    const Buffer staging(device, data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    std::memcpy(staging.mapped(), data.data(), data.size());

    submitAndWait(device, [&](VkCommandBuffer cmd) {
        // 1. UNDEFINED -> TRANSFER_DST: copies may only target images in
        //    TRANSFER_DST_OPTIMAL (or GENERAL). Old contents are discarded.
        transitionImage(cmd, {
            .image = dst.handle(),
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .srcStage = VK_PIPELINE_STAGE_2_NONE,
            .srcAccess = VK_ACCESS_2_NONE,
            .dstStage = VK_PIPELINE_STAGE_2_COPY_BIT,
            .dstAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        });

        // 2. Buffer -> image. bufferRowLength/ImageHeight 0 = tightly packed.
        //    The copy converts linear rows into the GPU's tiled layout.
        const VkBufferImageCopy region{
            .bufferOffset = 0,
            .bufferRowLength = 0,
            .bufferImageHeight = 0,
            .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0,
                                 .baseArrayLayer = 0, .layerCount = 1},
            .imageOffset = {0, 0, 0},
            .imageExtent = {extent.width, extent.height, 1},
        };
        vkCmdCopyBufferToImage(cmd, staging.handle(), dst.handle(),
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        // 3. TRANSFER_DST -> SHADER_READ_ONLY, and make the copy visible to
        //    fragment shader reads (also in later submissions, as for buffers).
        transitionImage(cmd, {
            .image = dst.handle(),
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .srcStage = VK_PIPELINE_STAGE_2_COPY_BIT,
            .srcAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT,
            .dstStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            .dstAccess = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        });
    });
}

} // namespace mc::vk
