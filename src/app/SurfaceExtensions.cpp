#include "app/SurfaceExtensions.h"

#include <QGuiApplication>

#include <stdexcept>
#include <string>

namespace mc::app {

std::vector<const char*> requiredSurfaceExtensions()
{
    // Generic surface support + the window-system specific variant.
    std::vector<const char*> extensions{"VK_KHR_surface"};

    const QString platform = QGuiApplication::platformName();
    if (platform == "wayland")
        extensions.push_back("VK_KHR_wayland_surface");
    else if (platform == "xcb")
        extensions.push_back("VK_KHR_xcb_surface");
    else if (platform == "windows")
        extensions.push_back("VK_KHR_win32_surface");
    else if (platform == "cocoa")
        extensions.push_back("VK_EXT_metal_surface");
    else
        throw std::runtime_error("Unsupported Qt platform for Vulkan: " + platform.toStdString());

    return extensions;
}

} // namespace mc::app
