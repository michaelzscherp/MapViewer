#include "vk/DeviceFeatures.h"

namespace mc::vk {

DeviceFeatures::DeviceFeatures(const DeviceFeatures& other)
    : core(other.core), v11(other.v11), v12(other.v12), v13(other.v13), v14(other.v14)
{
    link();
}

DeviceFeatures& DeviceFeatures::operator=(const DeviceFeatures& other)
{
    core = other.core;
    v11 = other.v11;
    v12 = other.v12;
    v13 = other.v13;
    v14 = other.v14;
    link();
    return *this;
}

DeviceFeatures DeviceFeatures::query(VkPhysicalDevice device)
{
    DeviceFeatures features;
    vkGetPhysicalDeviceFeatures2(device, &features.core);
    return features;
}

void DeviceFeatures::link()
{
    core.pNext = &v11;
    v11.pNext = &v12;
    v12.pNext = &v13;
    v13.pNext = &v14;
    v14.pNext = nullptr;
}

} // namespace mc::vk
