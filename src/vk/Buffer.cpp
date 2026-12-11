#include "vk/Buffer.h"

#include "vk/VkCheck.h"

namespace mc::vk {

Buffer::Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage,
               VkMemoryPropertyFlags memoryProperties)
    : m_size(size)
{
    const VkDevice dev = device.handle();

    // 1. The buffer object: size + how it will be used. Usage flags matter:
    //    using a buffer in a way not declared here is a validation error.
    const VkBufferCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,   // used by one queue family at a time
    };
    VkBuffer buffer = VK_NULL_HANDLE;
    VK_CHECK(vkCreateBuffer(dev, &info, nullptr, &buffer));
    m_buffer = BufferHandle(dev, buffer);

    // 2. Ask what memory it needs (size incl. padding, alignment, allowed types).
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(dev, buffer, &requirements);

    // 3. Allocate and bind (offset 0: the whole allocation belongs to this buffer).
    m_memory = allocateMemory(dev, device.physicalDevice().handle, requirements, memoryProperties);
    VK_CHECK(vkBindBufferMemory(dev, buffer, m_memory.handle(), 0));

    // 4. Persistently map host-visible memory.
    if (memoryProperties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
        VK_CHECK(vkMapMemory(dev, m_memory.handle(), 0, VK_WHOLE_SIZE, 0, &m_mapped));
}

} // namespace mc::vk
