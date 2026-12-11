#pragma once

// Command pools and command buffers.
//
// Commands are recorded into command buffers, which are allocated from a
// command pool. A pool belongs to one queue family and must only be used from
// one thread at a time (pools are not internally synchronized — which is what
// makes recording cheap and why multithreaded recording uses one pool per thread).
//
// Command buffers are freed together with their pool, so they are plain handles.

#include "vk/DeviceHandle.h"

#include <cstdint>

namespace mc::vk {

using CommandPool = DeviceHandle<VkCommandPool, vkDestroyCommandPool>;

// flags e.g. VK_COMMAND_POOL_CREATE_TRANSIENT_BIT (short-lived buffers) or
// VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT (reset buffers individually).
CommandPool createCommandPool(VkDevice device, uint32_t queueFamily, VkCommandPoolCreateFlags flags = 0);

VkCommandBuffer allocatePrimaryCommandBuffer(VkDevice device, VkCommandPool pool);

} // namespace mc::vk
