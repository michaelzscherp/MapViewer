#include "vk/VkCheck.h"

#include <vulkan/vk_enum_string_helper.h>

#include <format>

namespace mc::vk {

void throwVulkanError(VkResult result, const char* expression, std::source_location location)
{
    throw VulkanError(result, std::format("{} returned {} ({}:{})",
                                          expression, string_VkResult(result),
                                          location.file_name(), location.line()));
}

} // namespace mc::vk
