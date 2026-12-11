#include "vk/Sync.h"

#include "vk/VkCheck.h"

namespace mc::vk {

Semaphore createSemaphore(VkDevice device)
{
    const VkSemaphoreCreateInfo info{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore semaphore = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSemaphore(device, &info, nullptr, &semaphore));
    return Semaphore(device, semaphore);
}

Semaphore createTimelineSemaphore(VkDevice device, uint64_t initialValue)
{
    const VkSemaphoreTypeCreateInfo typeInfo{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
        .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
        .initialValue = initialValue,
    };
    const VkSemaphoreCreateInfo info{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &typeInfo};
    VkSemaphore semaphore = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSemaphore(device, &info, nullptr, &semaphore));
    return Semaphore(device, semaphore);
}

uint64_t timelineValue(VkDevice device, VkSemaphore semaphore)
{
    uint64_t value = 0;
    VK_CHECK(vkGetSemaphoreCounterValue(device, semaphore, &value));
    return value;
}

void waitTimeline(VkDevice device, VkSemaphore semaphore, uint64_t value)
{
    const VkSemaphoreWaitInfo info{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
        .semaphoreCount = 1,
        .pSemaphores = &semaphore,
        .pValues = &value,
    };
    VK_CHECK(vkWaitSemaphores(device, &info, UINT64_MAX));
}

Fence createFence(VkDevice device, bool signaled)
{
    const VkFenceCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = signaled ? VkFenceCreateFlags(VK_FENCE_CREATE_SIGNALED_BIT) : 0u,
    };
    VkFence fence = VK_NULL_HANDLE;
    VK_CHECK(vkCreateFence(device, &info, nullptr, &fence));
    return Fence(device, fence);
}

} // namespace mc::vk
