#include "vk/Shader.h"

#include "vk/VkCheck.h"

#include <cstdint>
#include <format>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace mc::vk {

namespace {

constexpr uint32_t kSpirvMagic = 0x07230203;

std::vector<uint32_t> readSpirv(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        throw std::runtime_error(std::format("Cannot open shader {}", path.string()));

    const std::streamsize size = file.tellg();
    if (size <= 0 || size % sizeof(uint32_t) != 0)
        throw std::runtime_error(std::format("Invalid SPIR-V size in {}", path.string()));

    // SPIR-V is a stream of 32-bit words: reading into uint32_t storage also
    // guarantees the alignment Vulkan requires for pCode.
    std::vector<uint32_t> code(static_cast<size_t>(size) / sizeof(uint32_t));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(code.data()), size);

    if (code[0] != kSpirvMagic)
        throw std::runtime_error(std::format("{} is not a SPIR-V file", path.string()));
    return code;
}

} // namespace

ShaderModule loadShaderModule(VkDevice device, const std::filesystem::path& path)
{
    const std::vector<uint32_t> code = readSpirv(path);

    const VkShaderModuleCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = code.size() * sizeof(uint32_t),   // in bytes!
        .pCode = code.data(),
    };
    VkShaderModule module = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(device, &info, nullptr, &module));
    return ShaderModule(device, module);
}

} // namespace mc::vk
