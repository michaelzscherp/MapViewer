#pragma once

// mc::vk::DeviceHandle<Handle, Destroy> — RAII owner for *simple* device-level
// Vulkan objects: everything destroyed by vkDestroyXxx(device, handle, allocator)
// that needs no other state (semaphores, fences, command pools, image views, ...).
//
//   vk::Semaphore s = vk::createSemaphore(device);   // destroyed automatically
//   vkQueueSubmit2(..., s.handle(), ...);
//
// Objects with more state (Swapchain, later Buffer/Image with memory) are their
// own classes, which can use DeviceHandle members internally.

#include <vulkan/vulkan.h>

#include <utility>

namespace mc::vk {

template <typename Handle, auto Destroy>
class DeviceHandle
{
public:
    DeviceHandle() = default;
    DeviceHandle(VkDevice device, Handle handle) noexcept : m_device(device), m_handle(handle) {}
    ~DeviceHandle() { reset(); }

    DeviceHandle(const DeviceHandle&) = delete;
    DeviceHandle& operator=(const DeviceHandle&) = delete;

    DeviceHandle(DeviceHandle&& other) noexcept
        : m_device(other.m_device), m_handle(std::exchange(other.m_handle, VK_NULL_HANDLE))
    {
    }

    DeviceHandle& operator=(DeviceHandle&& other) noexcept
    {
        if (this != &other) {
            reset();
            m_device = other.m_device;
            m_handle = std::exchange(other.m_handle, VK_NULL_HANDLE);
        }
        return *this;
    }

    Handle handle() const { return m_handle; }
    explicit operator bool() const { return m_handle != VK_NULL_HANDLE; }

    // Destroys the object now (no-op if empty).
    void reset() noexcept
    {
        if (m_handle != VK_NULL_HANDLE) {
            Destroy(m_device, m_handle, nullptr);
            m_handle = VK_NULL_HANDLE;
        }
    }

private:
    VkDevice m_device = VK_NULL_HANDLE;
    Handle m_handle = VK_NULL_HANDLE;
};

} // namespace mc::vk
