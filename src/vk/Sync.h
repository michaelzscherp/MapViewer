#pragma once

// Synchronization primitives.
//
//   Fence      GPU -> CPU: the CPU waits until submitted work has finished
//              (vkWaitForFences). Used to know when per-frame resources may be
//              reused.
//   Semaphore  GPU -> GPU: orders work between queue operations (acquire ->
//              submit -> present) without involving the CPU. "Binary" semaphores
//              are signaled once and waited on once.
//   Timeline   (Vulkan 1.2) a semaphore with a monotonically increasing 64-bit
//   semaphore  counter instead of a flag. Submissions signal "value N" and wait
//              for "value >= N"; the CPU can read the counter
//              (vkGetSemaphoreCounterValue) or wait for a value
//              (vkWaitSemaphores). One timeline replaces a whole set of fences
//              and binary semaphores — ideal for a stream of uploads.
//              (Swapchain acquire/present still require binary semaphores.)

#include "vk/DeviceHandle.h"

#include <cstdint>

namespace mc::vk {

using Semaphore = DeviceHandle<VkSemaphore, vkDestroySemaphore>;
using Fence = DeviceHandle<VkFence, vkDestroyFence>;

Semaphore createSemaphore(VkDevice device);
Semaphore createTimelineSemaphore(VkDevice device, uint64_t initialValue = 0);

// Current counter value of a timeline semaphore (does not block).
uint64_t timelineValue(VkDevice device, VkSemaphore semaphore);

// Blocks until the timeline semaphore reaches `value`.
void waitTimeline(VkDevice device, VkSemaphore semaphore, uint64_t value);

// `signaled = true` creates the fence in the signaled state, so the first wait
// on it returns immediately (useful for "wait until the previous use is done").
Fence createFence(VkDevice device, bool signaled);

} // namespace mc::vk
