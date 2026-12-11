#include "vk/Device.h"

#include "base/Log.h"
#include "vk/DeviceFeatures.h"
#include "vk/Memory.h"
#include "vk/VkCheck.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace mc::vk {

Device::Device(const PhysicalDevice& physicalDevice, const DeviceRequirements& requirements)
    : m_physicalDevice(physicalDevice)
{
    const QueueFamilyIndices& families = physicalDevice.queueFamilies;

    // --- Queues: one VkDeviceQueueCreateInfo per *distinct* family -----------
    std::set<uint32_t> uniqueFamilies{families.graphics};
    if (families.present)
        uniqueFamilies.insert(*families.present);
    if (families.dedicatedTransfer)
        uniqueFamilies.insert(*families.dedicatedTransfer);

    // Priorities (0..1) only matter between queues of the same family.
    const float queuePriority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    for (uint32_t family : uniqueFamilies) {
        queueInfos.push_back(VkDeviceQueueCreateInfo{
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = family,
            .queueCount = 1,
            .pQueuePriorities = &queuePriority,
        });
    }

    // --- Features: start with everything off, switch on what's required -----
    DeviceFeatures enabled;
    for (const FeatureRequirement& feature : requirements.features)
        feature.member(enabled) = VK_TRUE;

    // --- Create the device ---------------------------------------------------
    const VkDeviceCreateInfo createInfo{
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        // With VkPhysicalDeviceFeatures2 in pNext, pEnabledFeatures must be null.
        .pNext = enabled.chain(),
        .queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size()),
        .pQueueCreateInfos = queueInfos.data(),
        .enabledExtensionCount = static_cast<uint32_t>(requirements.extensions.size()),
        .ppEnabledExtensionNames = requirements.extensions.data(),
        .pEnabledFeatures = nullptr,
    };

    VK_CHECK(vkCreateDevice(physicalDevice.handle, &createInfo, nullptr, &m_device));

    vkGetDeviceQueue(m_device, families.graphics, 0, &m_graphicsQueue);
    if (families.present)
        vkGetDeviceQueue(m_device, *families.present, 0, &m_presentQueue);
    m_transferFamily = families.dedicatedTransfer.value_or(families.graphics);
    vkGetDeviceQueue(m_device, m_transferFamily, 0, &m_transferQueue);

    log::info("Logical device created (graphics family {}, present family {}, transfer family {}{})",
              families.graphics,
              families.present ? std::to_string(*families.present) : std::string("none"),
              m_transferFamily, families.dedicatedTransfer ? ", dedicated" : "");
    logMemoryProperties(physicalDevice.handle);
}

Device::~Device()
{
    destroy();
}

Device::Device(Device&& other) noexcept
    : m_physicalDevice(std::move(other.m_physicalDevice))
    , m_device(std::exchange(other.m_device, VK_NULL_HANDLE))
    , m_graphicsQueue(std::exchange(other.m_graphicsQueue, VK_NULL_HANDLE))
    , m_presentQueue(std::exchange(other.m_presentQueue, VK_NULL_HANDLE))
    , m_transferQueue(std::exchange(other.m_transferQueue, VK_NULL_HANDLE))
    , m_transferFamily(other.m_transferFamily)
{
}

Device& Device::operator=(Device&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_physicalDevice = std::move(other.m_physicalDevice);
        m_device = std::exchange(other.m_device, VK_NULL_HANDLE);
        m_graphicsQueue = std::exchange(other.m_graphicsQueue, VK_NULL_HANDLE);
        m_presentQueue = std::exchange(other.m_presentQueue, VK_NULL_HANDLE);
        m_transferQueue = std::exchange(other.m_transferQueue, VK_NULL_HANDLE);
        m_transferFamily = other.m_transferFamily;
    }
    return *this;
}

void Device::waitIdle() const
{
    VK_CHECK(vkDeviceWaitIdle(m_device));
}

void Device::destroy() noexcept
{
    if (m_device != VK_NULL_HANDLE) {
        // Queues are owned by the device and go away with it.
        vkDestroyDevice(m_device, nullptr);
        m_device = VK_NULL_HANDLE;
    }
}

} // namespace mc::vk
