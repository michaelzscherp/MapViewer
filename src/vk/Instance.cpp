#include "vk/Instance.h"

#include "base/Log.h"
#include "vk/VkCheck.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>

namespace mc::vk {

namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

std::string versionToString(uint32_t version)
{
    return std::format("{}.{}.{}", VK_API_VERSION_MAJOR(version),
                       VK_API_VERSION_MINOR(version), VK_API_VERSION_PATCH(version));
}

bool isLayerAvailable(const char* name)
{
    // The usual two-call pattern: first query the count, then fill the array.
    uint32_t count = 0;
    VK_CHECK(vkEnumerateInstanceLayerProperties(&count, nullptr));
    std::vector<VkLayerProperties> layers(count);
    VK_CHECK(vkEnumerateInstanceLayerProperties(&count, layers.data()));

    return std::ranges::any_of(layers, [name](const VkLayerProperties& layer) {
        return std::strcmp(layer.layerName, name) == 0;
    });
}

// layerName = nullptr: extensions of the implementation/loader. Otherwise the
// extensions a specific layer provides (e.g. the validation layer provides
// VK_EXT_layer_settings).
std::vector<VkExtensionProperties> availableInstanceExtensions(const char* layerName = nullptr)
{
    uint32_t count = 0;
    VK_CHECK(vkEnumerateInstanceExtensionProperties(layerName, &count, nullptr));
    std::vector<VkExtensionProperties> extensions(count);
    VK_CHECK(vkEnumerateInstanceExtensionProperties(layerName, &count, extensions.data()));
    return extensions;
}

// Called by the validation layer, possibly from any thread.
VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT /*types*/,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data,
                                             void* /*userData*/)
{
    log::Level level = log::Level::Debug;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        level = log::Level::Error;
    else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
        level = log::Level::Warning;
    else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT)
        level = log::Level::Info;

    // pMessageIdName (e.g. "VUID-vkCmdDraw-None-08600", "SYNC-HAZARD-WRITE-AFTER-WRITE")
    // identifies the rule: searchable in the spec and usable for filtering.
    if (data->pMessageIdName)
        log::write(level, std::format("[vulkan] [{}] {}", data->pMessageIdName, data->pMessage));
    else
        log::write(level, std::format("[vulkan] {}", data->pMessage));

    // VK_FALSE: don't abort the Vulkan call that triggered the message.
    // (VK_TRUE is meant for layer development only.)
    return VK_FALSE;
}

VkDebugUtilsMessengerCreateInfoEXT debugMessengerCreateInfo()
{
    return VkDebugUtilsMessengerCreateInfoEXT{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        // INFO/VERBOSE are very chatty (every object creation); enable when needed.
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
                         | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
                     | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
                     | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debugCallback,
    };
}

} // namespace

Instance::Instance(const InstanceConfig& config)
{
    // --- Loader version: can the installed loader do what we ask for? --------
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    VK_CHECK(vkEnumerateInstanceVersion(&loaderVersion));
    if (loaderVersion < config.apiVersion) {
        throw std::runtime_error(std::format("Vulkan loader supports {}, but {} is required",
                                             versionToString(loaderVersion),
                                             versionToString(config.apiVersion)));
    }

    // --- Extensions + layers -------------------------------------------------
    std::vector<const char*> extensions = config.extensions;
    std::vector<const char*> layers;

    bool validation = config.enableValidation;
    if (validation && !isLayerAvailable(kValidationLayer)) {
        log::warning("Validation requested, but {} is not installed", kValidationLayer);
        validation = false;
    }
    const bool syncValidation = validation && config.enableSyncValidation;
    if (validation) {
        layers.push_back(kValidationLayer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    if (syncValidation)
        extensions.push_back(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);

    auto available = availableInstanceExtensions();
    if (validation) {
        const auto fromLayer = availableInstanceExtensions(kValidationLayer);
        available.insert(available.end(), fromLayer.begin(), fromLayer.end());
    }
    for (const char* name : extensions) {
        const bool found = std::ranges::any_of(available, [name](const VkExtensionProperties& ext) {
            return std::strcmp(ext.extensionName, name) == 0;
        });
        if (!found)
            throw std::runtime_error(std::format("Instance extension {} is not supported", name));
    }

    // --- Create the instance -------------------------------------------------
    const VkApplicationInfo appInfo{
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = config.applicationName.c_str(),
        .applicationVersion = config.applicationVersion,
        .pEngineName = "MapCreator",
        .engineVersion = config.applicationVersion,
        .apiVersion = config.apiVersion,
    };

    // Chaining the messenger create-info into the instance create-info makes the
    // layer report problems in vkCreateInstance/vkDestroyInstance themselves —
    // a separately created messenger only exists *between* those calls.
    const VkDebugUtilsMessengerCreateInfoEXT messengerInfo = debugMessengerCreateInfo();

    // Layer settings (VK_EXT_layer_settings): configure the validation layer
    // from code instead of environment variables or vk_layer_settings.txt.
    const VkBool32 enabled = VK_TRUE;
    const VkLayerSettingEXT syncSetting{
        .pLayerName = kValidationLayer,
        .pSettingName = "validate_sync",
        .type = VK_LAYER_SETTING_TYPE_BOOL32_EXT,
        .valueCount = 1,
        .pValues = &enabled,
    };
    const VkLayerSettingsCreateInfoEXT layerSettings{
        .sType = VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT,
        .pNext = &messengerInfo,
        .settingCount = 1,
        .pSettings = &syncSetting,
    };

    // pNext chain: [layerSettings ->] messengerInfo
    const void* instancePNext = nullptr;
    if (syncValidation)
        instancePNext = &layerSettings;
    else if (validation)
        instancePNext = &messengerInfo;

    const VkInstanceCreateInfo createInfo{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = instancePNext,
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = static_cast<uint32_t>(layers.size()),
        .ppEnabledLayerNames = layers.data(),
        .enabledExtensionCount = static_cast<uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data(),
    };

    VK_CHECK(vkCreateInstance(&createInfo, nullptr, &m_instance));
    m_apiVersion = config.apiVersion;

    // --- Debug messenger -----------------------------------------------------
    if (validation) {
        // Extension functions are not exported by the loader library; they
        // have to be looked up through vkGetInstanceProcAddr.
        auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(m_instance, "vkCreateDebugUtilsMessengerEXT"));

        // The constructor hasn't finished, so the destructor won't run on throw:
        // clean up the already created instance ourselves.
        const VkResult result = createMessenger
            ? createMessenger(m_instance, &messengerInfo, nullptr, &m_debugMessenger)
            : VK_ERROR_EXTENSION_NOT_PRESENT;
        if (result != VK_SUCCESS) {
            destroy();
            VK_CHECK(result);
        }
    }

    log::info("Vulkan instance created (API {}, validation {})", versionToString(m_apiVersion),
              syncValidation ? "on + sync" : (validation ? "on" : "off"));
}

Instance::~Instance()
{
    destroy();
}

Instance::Instance(Instance&& other) noexcept
    : m_instance(std::exchange(other.m_instance, VK_NULL_HANDLE))
    , m_debugMessenger(std::exchange(other.m_debugMessenger, VK_NULL_HANDLE))
    , m_apiVersion(other.m_apiVersion)
{
}

Instance& Instance::operator=(Instance&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_instance = std::exchange(other.m_instance, VK_NULL_HANDLE);
        m_debugMessenger = std::exchange(other.m_debugMessenger, VK_NULL_HANDLE);
        m_apiVersion = other.m_apiVersion;
    }
    return *this;
}

void Instance::destroy() noexcept
{
    if (m_debugMessenger != VK_NULL_HANDLE) {
        auto destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(m_instance, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroyMessenger)
            destroyMessenger(m_instance, m_debugMessenger, nullptr);
        m_debugMessenger = VK_NULL_HANDLE;
    }
    if (m_instance != VK_NULL_HANDLE) {
        vkDestroyInstance(m_instance, nullptr);
        m_instance = VK_NULL_HANDLE;
    }
}

} // namespace mc::vk
