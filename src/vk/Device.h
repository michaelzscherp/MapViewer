#pragma once

// mc::vk::Device — owns the VkDevice (logical device) and its queues.
//
// The logical device is the application's "session" with one GPU: only the
// extensions and features enabled here can be used, and all resources
// (buffers, images, pipelines, ...) are created from it. Queues are not
// created separately; they are requested at device creation and then fetched.

#include "vk/PhysicalDevice.h"

#include <vulkan/vulkan.h>

namespace mc::vk {

class Device
{
public:
    Device(const PhysicalDevice& physicalDevice, const DeviceRequirements& requirements);
    ~Device();

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&& other) noexcept;
    Device& operator=(Device&& other) noexcept;

    VkDevice handle() const { return m_device; }
    const PhysicalDevice& physicalDevice() const { return m_physicalDevice; }
    const QueueFamilyIndices& queueFamilies() const { return m_physicalDevice.queueFamilies; }

    VkQueue graphicsQueue() const { return m_graphicsQueue; }
    VkQueue presentQueue() const { return m_presentQueue; }   // may equal graphicsQueue()

    // Queue for uploads: the dedicated transfer queue if the GPU has one,
    // else the graphics queue. Submissions to one VkQueue must not overlap
    // (external synchronization) — all ours come from the main thread.
    VkQueue transferQueue() const { return m_transferQueue; }
    uint32_t transferFamily() const { return m_transferFamily; }

    // Blocks until the GPU has finished all submitted work (e.g. before teardown).
    void waitIdle() const;

private:
    void destroy() noexcept;

    PhysicalDevice m_physicalDevice;
    VkDevice m_device = VK_NULL_HANDLE;
    VkQueue m_graphicsQueue = VK_NULL_HANDLE;
    VkQueue m_presentQueue = VK_NULL_HANDLE;
    VkQueue m_transferQueue = VK_NULL_HANDLE;
    uint32_t m_transferFamily = 0;
};

} // namespace mc::vk
