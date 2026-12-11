#pragma once

// Shader modules: a VkShaderModule wraps SPIR-V code (compiled from Slang at
// build time). It is only needed while creating pipelines; the pipeline keeps
// its own compiled copy, so modules can be destroyed right afterwards.
//
// (With Vulkan 1.4 / maintenance5 the SPIR-V could also be passed directly in
// the pipeline's shader stage pNext, skipping the module object entirely.)

#include "vk/DeviceHandle.h"

#include <filesystem>

namespace mc::vk {

using ShaderModule = DeviceHandle<VkShaderModule, vkDestroyShaderModule>;

// Loads a .spv file. Throws std::runtime_error if the file can't be read or
// isn't valid SPIR-V (size not a multiple of 4, wrong magic number).
ShaderModule loadShaderModule(VkDevice device, const std::filesystem::path& path);

} // namespace mc::vk
