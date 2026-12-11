#include "vk/Commands.h"

#include "vk/VkCheck.h"

namespace mc::vk {

CommandPool createCommandPool(VkDevice device, uint32_t queueFamily, VkCommandPoolCreateFlags flags)
{
    const VkCommandPoolCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = flags,
        .queueFamilyIndex = queueFamily,
    };
    VkCommandPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateCommandPool(device, &info, nullptr, &pool));
    return CommandPool(device, pool);
}

VkCommandBuffer allocatePrimaryCommandBuffer(VkDevice device, VkCommandPool pool)
{
    // Primary: submitted directly to a queue. (Secondary buffers are executed
    // from primary ones — not needed with dynamic rendering for now.)
    const VkCommandBufferAllocateInfo info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer buffer = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(device, &info, &buffer));
    return buffer;
}

} // namespace mc::vk
