#pragma once

// What the renderer needs from a GPU, in one place. Adding a feature that the
// rendering code relies on means adding it here.

#include "vk/PhysicalDevice.h"

namespace mc::render {

vk::DeviceRequirements deviceRequirements(VkSurfaceKHR presentSurface);

} // namespace mc::render
