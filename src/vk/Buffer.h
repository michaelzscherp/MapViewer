#pragma once

// mc::vk::Buffer — a VkBuffer plus its own dedicated memory allocation.
//
// The VkBuffer only describes the buffer (size, usage); memory is allocated
// separately and *bound* to it. Here every buffer gets its own allocation,
// which is simple but doesn't scale: drivers limit the number of allocations
// (maxMemoryAllocationCount, often 4096) and allocating is slow. Real
// allocators (VMA, later) sub-allocate many resources from large blocks.
//
// Host-visible buffers are mapped persistently: mapped() stays valid for the
// buffer's lifetime (mapping/unmapping every frame is unnecessary in Vulkan).
//
// Rule of zero: the DeviceHandle members provide move semantics. Members are
// destroyed in reverse order: buffer first, then its memory (freeing memory
// also unmaps it).

#include "vk/Device.h"
#include "vk/Memory.h"

namespace mc::vk {

using BufferHandle = DeviceHandle<VkBuffer, vkDestroyBuffer>;

class Buffer
{
public:
    Buffer() = default;

    // usage: e.g. VERTEX_BUFFER | TRANSFER_DST. memoryProperties: e.g.
    // DEVICE_LOCAL (GPU only) or HOST_VISIBLE | HOST_COHERENT (CPU writable).
    Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage,
           VkMemoryPropertyFlags memoryProperties);

    VkBuffer handle() const { return m_buffer.handle(); }
    VkDeviceSize size() const { return m_size; }

    // CPU pointer to the contents; nullptr if the memory is not host-visible.
    void* mapped() const { return m_mapped; }

private:
    DeviceMemory m_memory;   // declared first -> destroyed last
    BufferHandle m_buffer;
    VkDeviceSize m_size = 0;
    void* m_mapped = nullptr;
};

} // namespace mc::vk
