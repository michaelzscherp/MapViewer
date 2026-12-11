#include "vk/PhysicalDevice.h"

#include "base/Log.h"
#include "vk/VkCheck.h"

#include <vulkan/vk_enum_string_helper.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>

namespace mc::vk {

namespace {

std::string versionToString(uint32_t version)
{
    return std::format("{}.{}.{}", VK_API_VERSION_MAJOR(version),
                       VK_API_VERSION_MINOR(version), VK_API_VERSION_PATCH(version));
}

std::string_view deviceTypeName(VkPhysicalDeviceType type)
{
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return "discrete";
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated";
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return "virtual";
    case VK_PHYSICAL_DEVICE_TYPE_CPU:            return "cpu";
    default:                                     return "other";
    }
}

int deviceTypeScore(VkPhysicalDeviceType type)
{
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return 1000;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 100;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return 10;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:            return 1;
    default:                                     return 0;
    }
}

std::vector<VkPhysicalDevice> enumeratePhysicalDevices(VkInstance instance)
{
    uint32_t count = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
    std::vector<VkPhysicalDevice> devices(count);
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));
    return devices;
}

// Reads the base properties plus driver name/info from the Vulkan 1.2 properties.
void readProperties(PhysicalDevice& device)
{
    VkPhysicalDeviceVulkan12Properties v12{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
    VkPhysicalDeviceProperties2 properties{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &v12};

    vkGetPhysicalDeviceProperties2(device.handle, &properties);

    device.properties = properties.properties;
    device.driverInfo = std::format("{} {}", v12.driverName, v12.driverInfo);
}

void checkExtensions(VkPhysicalDevice device, const DeviceRequirements& requirements,
                     std::vector<std::string>& problems)
{
    uint32_t count = 0;
    VK_CHECK(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr));
    std::vector<VkExtensionProperties> available(count);
    VK_CHECK(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, available.data()));

    for (const char* name : requirements.extensions) {
        const bool found = std::ranges::any_of(available, [name](const VkExtensionProperties& ext) {
            return std::strcmp(ext.extensionName, name) == 0;
        });
        if (!found)
            problems.push_back(std::format("missing extension {}", name));
    }
}

void checkFeatures(VkPhysicalDevice device, const DeviceRequirements& requirements,
                   std::vector<std::string>& problems)
{
    DeviceFeatures supported = DeviceFeatures::query(device);
    for (const FeatureRequirement& feature : requirements.features) {
        if (!feature.member(supported))
            problems.push_back(std::format("missing feature {}", feature.name));
    }
}

// Logs all queue families (useful to understand the hardware) and picks the
// graphics and present families, preferring one family that can do both.
std::optional<QueueFamilyIndices> findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface,
                                                    std::vector<std::string>& problems)
{
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;
    std::optional<uint32_t> dedicatedTransfer;
    bool foundCombined = false;   // one family that does graphics + present

    for (uint32_t i = 0; i < count; ++i) {
        const bool hasGraphics = families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;

        // First transfer-only family (sparse binding etc. may be set too).
        const VkQueueFlags flags = families[i].queueFlags;
        if (!dedicatedTransfer && (flags & VK_QUEUE_TRANSFER_BIT)
            && !(flags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)))
            dedicatedTransfer = i;

        VkBool32 canPresent = VK_FALSE;
        if (surface != VK_NULL_HANDLE)
            VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &canPresent));

        log::debug("    queue family {}: {} queue(s), {}{}", i, families[i].queueCount,
                   string_VkQueueFlags(families[i].queueFlags), canPresent ? ", present" : "");

        if (foundCombined)
            continue;
        if (hasGraphics && canPresent) {
            graphics = present = i;
            foundCombined = true;
            continue;
        }
        // Fallback: separate families (first match of each).
        if (hasGraphics && !graphics)
            graphics = i;
        if (canPresent && !present)
            present = i;
    }

    if (!graphics)
        problems.push_back("no graphics queue family");
    if (surface != VK_NULL_HANDLE && !present)
        problems.push_back("no queue family can present to the surface");
    if (!problems.empty())
        return std::nullopt;

    return QueueFamilyIndices{.graphics = *graphics, .present = present, .dedicatedTransfer = dedicatedTransfer};
}

} // namespace

PhysicalDevice selectPhysicalDevice(VkInstance instance, const DeviceRequirements& requirements)
{
    std::optional<PhysicalDevice> best;
    int bestScore = -1;

    log::info("Physical devices:");
    for (VkPhysicalDevice handle : enumeratePhysicalDevices(instance)) {
        PhysicalDevice candidate{.handle = handle};
        readProperties(candidate);

        log::info("  {} ({}, Vulkan {}, {})", candidate.name(),
                  deviceTypeName(candidate.properties.deviceType),
                  versionToString(candidate.properties.apiVersion), candidate.driverInfo);

        std::vector<std::string> problems;
        if (candidate.properties.apiVersion < requirements.minApiVersion) {
            // Feature queries for newer versions would be invalid: stop here.
            problems.push_back(std::format("Vulkan {} required",
                                           versionToString(requirements.minApiVersion)));
        } else {
            checkExtensions(handle, requirements, problems);
            checkFeatures(handle, requirements, problems);
            if (auto families = findQueueFamilies(handle, requirements.presentSurface, problems))
                candidate.queueFamilies = *families;
        }

        if (!problems.empty()) {
            for (const std::string& problem : problems)
                log::info("    rejected: {}", problem);
            continue;
        }

        const int score = deviceTypeScore(candidate.properties.deviceType);
        log::info("    suitable (score {})", score);
        if (score > bestScore) {
            bestScore = score;
            best = std::move(candidate);
        }
    }

    if (!best)
        throw std::runtime_error("No Vulkan device meets the requirements");

    log::info("Selected GPU: {}", best->name());
    return *best;
}

} // namespace mc::vk
