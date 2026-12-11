#pragma once

// Device memory basics.
//
// A GPU reports memory *heaps* (physical pools: VRAM, system RAM, ...) and
// memory *types* (property combinations, each living in one heap):
//
//   DEVICE_LOCAL   fast for the GPU (VRAM on discrete GPUs)
//   HOST_VISIBLE   the CPU can map it (vkMapMemory)
//   HOST_COHERENT  CPU writes are visible to the GPU without explicit flushes
//   HOST_CACHED    CPU reads are cached (good for GPU -> CPU readback)
//
// Every resource reports which types it can live in (memoryTypeBits); we pick
// the first allowed type that has all the properties we need.

#include "vk/DeviceHandle.h"

#include <cstdint>

namespace mc::vk {

using DeviceMemory = DeviceHandle<VkDeviceMemory, vkFreeMemory>;

// Index of the first memory type allowed by `typeBits` (from
// VkMemoryRequirements) that has all `properties`. Throws if there is none.
uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeBits,
                        VkMemoryPropertyFlags properties);

// Allocates memory fitting `requirements` with the given properties.
DeviceMemory allocateMemory(VkDevice device, VkPhysicalDevice physicalDevice,
                            const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties);

// Logs heaps and types (debug level) — worth reading once for your GPU.
void logMemoryProperties(VkPhysicalDevice physicalDevice);

} // namespace mc::vk
