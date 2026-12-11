#pragma once

// Error handling for Vulkan calls.
//
//   VK_CHECK(vkCreateInstance(&info, nullptr, &instance));
//
// VkResult values: negative = error, VK_SUCCESS = 0, positive = *success* codes
// with extra information (VK_INCOMPLETE, VK_SUBOPTIMAL_KHR, VK_TIMEOUT, ...).
// VK_CHECK therefore only throws on negative values. Calls whose results need
// handling (e.g. VK_ERROR_OUT_OF_DATE_KHR on swapchain acquire) are checked
// explicitly at the call site instead.
//
// Policy: a failing Vulkan call is treated as unrecoverable for the current
// operation and throws mc::vk::VulkanError; the application decides at a
// higher level what to do (show message, exit).

#include <vulkan/vulkan.h>

#include <source_location>
#include <stdexcept>
#include <string>

namespace mc::vk {

class VulkanError : public std::runtime_error
{
public:
    VulkanError(VkResult result, const std::string& message)
        : std::runtime_error(message), m_result(result) {}

    VkResult result() const { return m_result; }

private:
    VkResult m_result;
};

// Out of line (VkCheck.cpp) so the error path doesn't bloat every call site.
[[noreturn]] void throwVulkanError(VkResult result, const char* expression,
                                   std::source_location location);

inline void check(VkResult result, const char* expression,
                  std::source_location location = std::source_location::current())
{
    if (result < 0) [[unlikely]]
        throwVulkanError(result, expression, location);
}

} // namespace mc::vk

// Macro only to capture the expression text; file/line come from source_location.
#define VK_CHECK(expr) ::mc::vk::check((expr), #expr)
