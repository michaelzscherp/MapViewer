#pragma once

// mc::vk::DeviceFeatures — the chain of feature structs for Vulkan 1.0 – 1.4.
//
// Vulkan reports and enables optional features through structs linked by their
// pNext pointers:
//
//   VkPhysicalDeviceFeatures2 -> Vulkan11Features -> Vulkan12Features
//                             -> Vulkan13Features -> Vulkan14Features
//
// The same chain is used twice:
//   - query:  the driver fills in what the device *supports*
//             (vkGetPhysicalDeviceFeatures2)
//   - enable: we set what we *want* and pass the chain to vkCreateDevice
//
// Because members point into the object itself, copying must re-link the
// chain; that's why copy operations are implemented by hand.

#include <vulkan/vulkan.h>

#include <vector>

namespace mc::vk {

struct DeviceFeatures
{
    VkPhysicalDeviceFeatures2 core{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceVulkan11Features v11{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features v12{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features v13{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan14Features v14{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};

    DeviceFeatures() { link(); }
    DeviceFeatures(const DeviceFeatures& other);
    DeviceFeatures& operator=(const DeviceFeatures& other);

    // Fills the chain with what `device` supports. The device must support
    // Vulkan 1.4, otherwise the 1.4 struct in the chain is invalid.
    static DeviceFeatures query(VkPhysicalDevice device);

    // Start of the chain, e.g. for VkDeviceCreateInfo::pNext.
    const VkPhysicalDeviceFeatures2* chain() const { return &core; }

private:
    void link();
};

// One required feature: a readable name + how to reach its VkBool32 in the chain.
struct FeatureRequirement
{
    const char* name;
    VkBool32& (*member)(DeviceFeatures&);
};

} // namespace mc::vk

// Declares a FeatureRequirement from a path into DeviceFeatures, e.g.
//   MC_VK_FEATURE(v13.dynamicRendering)
//   MC_VK_FEATURE(core.features.samplerAnisotropy)
// The macro only exists to get the name as a string without repeating it.
#define MC_VK_FEATURE(path)                                                     \
    ::mc::vk::FeatureRequirement                                                \
    {                                                                           \
        #path, [](::mc::vk::DeviceFeatures& f) -> VkBool32& { return f.path; }  \
    }
