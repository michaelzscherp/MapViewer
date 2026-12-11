#pragma once

// Instance extensions needed to create a VkSurfaceKHR for the Qt platform in
// use (wayland, xcb, windows, ...). Must be called after QGuiApplication exists.
//
// Normally QVulkanInstance enables these itself, but since we create the
// VkInstance ourselves and only hand it to Qt, we have to enable them.

#include <vector>

namespace mc::app {

std::vector<const char*> requiredSurfaceExtensions();

} // namespace mc::app
