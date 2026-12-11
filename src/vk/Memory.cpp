#include "vk/Memory.h"

#include "base/Log.h"
#include "vk/VkCheck.h"

#include <vulkan/vk_enum_string_helper.h>

#include <format>
#include <stdexcept>

namespace mc::vk {

uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeBits,
                        VkMemoryPropertyFlags properties)
{
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memory);

    // Types are ordered by the driver roughly from "best" to "worst" for a
    // given property set, so the first match is a good choice.
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        const bool allowed = typeBits & (1u << i);
        const bool hasProperties = (memory.memoryTypes[i].propertyFlags & properties) == properties;
        if (allowed && hasProperties)
            return i;
    }
    throw std::runtime_error(std::format("No memory type with properties {}",
                                         string_VkMemoryPropertyFlags(properties)));
}

DeviceMemory allocateMemory(VkDevice device, VkPhysicalDevice physicalDevice,
                            const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties)
{
    const VkMemoryAllocateInfo info{
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,   // may be larger than what we asked for
        .memoryTypeIndex = findMemoryType(physicalDevice, requirements.memoryTypeBits, properties),
    };
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateMemory(device, &info, nullptr, &memory));
    return DeviceMemory(device, memory);
}

void logMemoryProperties(VkPhysicalDevice physicalDevice)
{
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memory);

    for (uint32_t h = 0; h < memory.memoryHeapCount; ++h) {
        const VkMemoryHeap& heap = memory.memoryHeaps[h];
        log::debug("  memory heap {}: {} MiB{}", h, heap.size / (1024 * 1024),
                   (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? ", device local" : "");

        for (uint32_t t = 0; t < memory.memoryTypeCount; ++t) {
            const VkMemoryType& type = memory.memoryTypes[t];
            if (type.heapIndex == h) {
                log::debug("    type {}: {}", t,
                           type.propertyFlags ? string_VkMemoryPropertyFlags(type.propertyFlags)
                                              : std::string("(no flags)"));
            }
        }
    }
}

} // namespace mc::vk
