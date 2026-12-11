#pragma once

// GPU selection.
//
// A VkPhysicalDevice is a GPU (or software rasterizer) as reported by the
// driver; it is not created or destroyed, only enumerated. Selection checks
// each device against DeviceRequirements, logs why devices are rejected, and
// picks the best remaining one (discrete > integrated > virtual > CPU).

#include "vk/DeviceFeatures.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

namespace mc::vk {

struct DeviceRequirements
{
    // The device must support at least this version. Must be 1.4 currently,
    // because DeviceFeatures always chains the 1.4 feature struct.
    uint32_t minApiVersion = VK_API_VERSION_1_4;

    std::vector<const char*> extensions;         // e.g. VK_KHR_swapchain
    std::vector<FeatureRequirement> features;    // see MC_VK_FEATURE

    // If set, a queue family must be able to present to this surface.
    VkSurfaceKHR presentSurface = VK_NULL_HANDLE;
};

// Which queue family is used for what. Graphics and present are usually the
// same family; they only differ on unusual hardware.
struct QueueFamilyIndices
{
    uint32_t graphics = 0;
    std::optional<uint32_t> present;
    // A family with TRANSFER but without GRAPHICS/COMPUTE: on discrete GPUs
    // the copy (DMA) engines, which run in parallel to rendering. Absent on
    // many integrated GPUs — uploads then use the graphics queue.
    std::optional<uint32_t> dedicatedTransfer;
};

struct PhysicalDevice
{
    VkPhysicalDevice handle = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties{};
    std::string driverInfo;   // e.g. "NVIDIA 580.x"
    QueueFamilyIndices queueFamilies;

    std::string_view name() const { return properties.deviceName; }
};

// Throws std::runtime_error if no device meets the requirements.
PhysicalDevice selectPhysicalDevice(VkInstance instance, const DeviceRequirements& requirements);

} // namespace mc::vk
