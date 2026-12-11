#include "vk/AsyncUploader.h"

#include "base/Log.h"
#include "vk/Barriers.h"
#include "vk/VkCheck.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <stdexcept>

namespace mc::vk {

AsyncUploader::AsyncUploader(const Device& device, VkDeviceSize stagingSize)
    : m_device(device)
    , m_transferFamily(device.transferFamily())
    , m_graphicsFamily(device.queueFamilies().graphics)
    , m_staging(device, stagingSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
    , m_ring(stagingSize)
    , m_timeline(createTimelineSemaphore(device.handle(), 0))
    // RESET_COMMAND_BUFFER: command buffers are recycled one by one
    // (vkBeginCommandBuffer implicitly resets them), not via the whole pool.
    , m_commandPool(createCommandPool(device.handle(), m_transferFamily,
                                      VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT))
{
    // vkCmdCopyBufferToImage needs bufferOffset to be a multiple of the texel
    // size and of 4; the device also reports an alignment it copies fastest.
    const VkDeviceSize optimal = device.physicalDevice().properties.limits.optimalBufferCopyOffsetAlignment;
    m_copyAlignment = std::max<VkDeviceSize>(16, optimal);

    log::info("Async uploads: {} MiB staging ring, transfer family {}{}", stagingSize >> 20,
              m_transferFamily, ownershipTransfer() ? " (queue family ownership transfer)" : "");
}

AsyncUploader::~AsyncUploader()
{
    // Command buffers and staging memory may still be in use by the GPU.
    // (The images being written are the caller's; see header.)
    try {
        if (!m_inFlight.empty())
            waitTimeline(m_device.handle(), m_timeline.handle(), m_inFlight.back().ticket);
    } catch (const std::exception& e) {
        log::error("AsyncUploader: {}", e.what());   // destructors must not throw
    }
    // An open (never submitted) batch is simply dropped: destroying the pool
    // frees command buffers in any state. Ending it here would be invalid
    // anyway if the images it references were destroyed already.
}

VkCommandBuffer AsyncUploader::currentBatch()
{
    if (m_open.cmd != VK_NULL_HANDLE)
        return m_open.cmd;

    if (!m_freeCommandBuffers.empty()) {
        m_open.cmd = m_freeCommandBuffers.back();
        m_freeCommandBuffers.pop_back();
    } else {
        m_open.cmd = allocatePrimaryCommandBuffer(m_device.handle(), m_commandPool.handle());
    }
    m_open.ticket = m_nextTicket;

    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VK_CHECK(vkBeginCommandBuffer(m_open.cmd, &beginInfo));
    return m_open.cmd;
}

VkDeviceSize AsyncUploader::allocateStaging(VkDeviceSize size)
{
    if (size > m_ring.capacity())
        throw std::length_error("AsyncUploader: upload larger than the staging ring");

    while (true) {
        if (const auto offset = m_ring.allocate(size, m_copyAlignment, m_nextTicket))
            return *offset;

        // Ring full. If the space is held by the open batch itself, submit it
        // first — waiting for an unsubmitted batch would wait forever.
        const uint64_t oldest = *m_ring.oldestTag();
        if (oldest >= m_nextTicket)
            flush();
        log::debug("Staging ring full: waiting for upload batch {}", oldest);
        waitTimeline(m_device.handle(), m_timeline.handle(), oldest);
        poll();
    }
}

uint64_t AsyncUploader::uploadImage(const Image& image, std::span<const std::byte> texels)
{
    const VkExtent2D extent = image.extent();
    const size_t expected = size_t(extent.width) * extent.height * bytesPerTexel(image.format());
    if (texels.size() != expected)
        throw std::invalid_argument("AsyncUploader::uploadImage: data size does not match the image");

    // 1. CPU -> staging ring. HOST_COHERENT: no flush needed; the submit
    //    makes host writes visible to the device.
    const VkDeviceSize offset = allocateStaging(texels.size());
    std::memcpy(static_cast<std::byte*>(m_staging.mapped()) + offset, texels.data(), texels.size());

    const VkCommandBuffer cmd = currentBatch();

    // 2. UNDEFINED -> TRANSFER_DST: discard (there are no old contents).
    transitionImage(cmd, {
        .image = image.handle(),
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcStage = VK_PIPELINE_STAGE_2_NONE,
        .srcAccess = VK_ACCESS_2_NONE,
        .dstStage = VK_PIPELINE_STAGE_2_COPY_BIT,
        .dstAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT,
    });

    // 3. The copy itself.
    const VkBufferImageCopy region{
        .bufferOffset = offset,
        .bufferRowLength = 0,     // 0 = tightly packed
        .bufferImageHeight = 0,
        .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0,
                             .baseArrayLayer = 0, .layerCount = 1},
        .imageOffset = {0, 0, 0},
        .imageExtent = {extent.width, extent.height, 1},
    };
    vkCmdCopyBufferToImage(cmd, m_staging.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &region);

    // 4. Hand over to the graphics queue: TRANSFER_DST -> SHADER_READ_ONLY.
    //    With an ownership transfer this is the *release* half: dst stage and
    //    access belong to the acquire (recordAcquire) and are NONE here.
    //    Without one, a plain barrier for the later fragment shader reads
    //    (on another submission, ordered by the timeline semaphore).
    transitionImage(cmd, {
        .image = image.handle(),
        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcStage = VK_PIPELINE_STAGE_2_COPY_BIT,
        .srcAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT,
        .dstStage = ownershipTransfer() ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccess = ownershipTransfer() ? VK_ACCESS_2_NONE : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        .srcQueueFamily = ownershipTransfer() ? m_transferFamily : VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamily = ownershipTransfer() ? m_graphicsFamily : VK_QUEUE_FAMILY_IGNORED,
    });

    return m_open.ticket;
}

void AsyncUploader::flush()
{
    if (m_open.cmd == VK_NULL_HANDLE)
        return;
    VK_CHECK(vkEndCommandBuffer(m_open.cmd));

    // Signal the batch's ticket once all its commands have completed.
    const VkSemaphoreSubmitInfo signalInfo{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = m_timeline.handle(),
        .value = m_open.ticket,
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
    };
    const VkCommandBufferSubmitInfo commandInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = m_open.cmd,
    };
    const VkSubmitInfo2 submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &commandInfo,
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos = &signalInfo,
    };
    // No fence: the timeline semaphore tells us everything a fence would.
    VK_CHECK(vkQueueSubmit2(m_device.transferQueue(), 1, &submitInfo, VK_NULL_HANDLE));

    m_inFlight.push_back(m_open);
    m_open = {};
    ++m_nextTicket;
}

uint64_t AsyncUploader::poll()
{
    m_completed = timelineValue(m_device.handle(), m_timeline.handle());

    // Recycle what the completed batches used.
    m_ring.release(m_completed);
    std::erase_if(m_inFlight, [&](const Batch& batch) {
        if (batch.ticket > m_completed)
            return false;
        m_freeCommandBuffers.push_back(batch.cmd);
        return true;
    });
    return m_completed;
}

void AsyncUploader::recordAcquire(VkCommandBuffer graphicsCmd, VkImage image) const
{
    if (!ownershipTransfer())
        return;   // the release barrier already did everything

    // The acquire half: same layouts and families as the release. Its src
    // stage is the stage the semaphore wait blocks (kAcquireWaitStage), which
    // chains it after the wait; src access is ignored for an acquire.
    transitionImage(graphicsCmd, {
        .image = image,
        .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcStage = kAcquireWaitStage,
        .srcAccess = VK_ACCESS_2_NONE,
        .dstStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        .dstAccess = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        .srcQueueFamily = m_transferFamily,
        .dstQueueFamily = m_graphicsFamily,
    });
}

} // namespace mc::vk
