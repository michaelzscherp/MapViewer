#pragma once

// mc::vk::Instance — owns the VkInstance and (optionally) the debug messenger.
//
// The instance is the connection between the application and the Vulkan
// loader. Everything "global" lives here: which API version we target, which
// instance extensions (e.g. surface support for the window system) and which
// layers (e.g. validation) are active.

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

namespace mc::vk {

struct InstanceConfig
{
    std::string applicationName = "MapCreator";
    uint32_t applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);

    // Highest Vulkan version the application uses.
    uint32_t apiVersion = VK_API_VERSION_1_4;

    // Instance extensions required by the caller, e.g. VK_KHR_surface +
    // the platform surface extension. Missing ones are a hard error.
    std::vector<const char*> extensions;

    // Enables VK_LAYER_KHRONOS_validation + a debug messenger that routes
    // messages to mc::log. If the layer is not installed, a warning is logged.
    bool enableValidation = false;

    // Additionally enables *synchronization validation* (only with validation
    // on): detects data hazards between commands — missing or wrong barriers,
    // read-after-write races — which the default checks don't. Noticeably
    // slower, so opt-in. Set via VK_EXT_layer_settings at instance creation.
    bool enableSyncValidation = false;
};

class Instance
{
public:
    explicit Instance(const InstanceConfig& config);
    ~Instance();

    // Owns Vulkan handles: not copyable, but movable.
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    Instance(Instance&& other) noexcept;
    Instance& operator=(Instance&& other) noexcept;

    VkInstance handle() const { return m_instance; }
    uint32_t apiVersion() const { return m_apiVersion; }
    bool isValidationEnabled() const { return m_debugMessenger != VK_NULL_HANDLE; }

private:
    void destroy() noexcept;

    VkInstance m_instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
    uint32_t m_apiVersion = 0;
};

} // namespace mc::vk
