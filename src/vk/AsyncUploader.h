#pragma once

// mc::vk::AsyncUploader — non-blocking image uploads on the transfer queue.
//
//   CPU:      uploadImage() copies texels into a persistently mapped staging
//             ring buffer and records the copy into the current *batch*
//             (one command buffer). Returns at once with a ticket.
//   flush():  submits the batch to the transfer queue; the submission
//             signals a timeline semaphore with the batch's ticket value.
//   GPU:      the copy engine copies while the graphics queue keeps rendering.
//   Later:    completedValue() >= ticket -> the upload is done. The graphics
//             queue then acquires the image (recordAcquire) and its submit
//             waits on the timeline value (already reached: free).
//
// Queue family ownership: images are EXCLUSIVE (one family at a time). The
// transfer family *releases* the image at the end of its batch, the graphics
// family *acquires* it before the first use — two halves of one barrier.
// Without the acquire, the contents are undefined on the graphics queue
// (validation: queue family ownership errors). If the transfer queue is the
// graphics family (no dedicated copy engine), no transfer is needed.
//
// Lifetime: staging memory and command buffers are recycled once their
// ticket has completed; the caller must keep each image alive until its
// ticket completed (or the device is idle).

#include "base/RingAllocator.h"
#include "vk/Buffer.h"
#include "vk/Commands.h"
#include "vk/Device.h"
#include "vk/Image.h"
#include "vk/Sync.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mc::vk {

class AsyncUploader
{
public:
    AsyncUploader(const Device& device, VkDeviceSize stagingSize);
    ~AsyncUploader();

    AsyncUploader(const AsyncUploader&) = delete;
    AsyncUploader& operator=(const AsyncUploader&) = delete;

    // Records the upload of the whole image (tightly packed texels) into the
    // pending batch. Returns the ticket: the timeline value that is reached
    // once the upload (incl. its release barrier) has completed. Blocks only
    // if the staging ring is full (waits for older batches).
    uint64_t uploadImage(const Image& image, std::span<const std::byte> texels);

    // Submits the pending batch, if any. Call once per frame.
    void flush();

    // Highest completed ticket (polls the timeline; does not block). Also
    // recycles staging space and command buffers of completed batches.
    uint64_t poll();

    // Records the matching acquire barrier on the graphics queue for an image
    // whose ticket has completed: TRANSFER_DST -> SHADER_READ_ONLY, for
    // sampling in fragment shaders. The submit containing it must wait on
    // timeline() >= ticket at stage kAcquireWaitStage.
    void recordAcquire(VkCommandBuffer graphicsCmd, VkImage image) const;
    static constexpr VkPipelineStageFlags2 kAcquireWaitStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

    VkSemaphore timeline() const { return m_timeline.handle(); }

private:
    struct Batch
    {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        uint64_t ticket = 0;   // timeline value signaled when done
    };

    VkCommandBuffer currentBatch();   // begins a batch if none is open
    VkDeviceSize allocateStaging(VkDeviceSize size);
    bool ownershipTransfer() const { return m_transferFamily != m_graphicsFamily; }

    const Device& m_device;
    uint32_t m_transferFamily;
    uint32_t m_graphicsFamily;

    Buffer m_staging;           // HOST_VISIBLE | HOST_COHERENT, persistently mapped
    RingAllocator m_ring;
    VkDeviceSize m_copyAlignment;

    Semaphore m_timeline;
    uint64_t m_nextTicket = 1;  // value the open/next batch will signal
    uint64_t m_completed = 0;   // last polled timeline value

    CommandPool m_commandPool;  // transfer family
    Batch m_open;                       // recording, not yet submitted
    std::vector<Batch> m_inFlight;      // submitted, not yet completed
    std::vector<VkCommandBuffer> m_freeCommandBuffers;
};

} // namespace mc::vk
