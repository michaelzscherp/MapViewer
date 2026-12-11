#pragma once

// Descriptors: how shaders find resources (buffers, images, samplers).
//
//   DescriptorSetLayout  the *type*: "binding 0 = uniform buffer, fragment stage"
//   DescriptorPool       the allocator that descriptor sets come from
//   VkDescriptorSet      an *instance*: "binding 0 -> this buffer, offset, size"
//
// The pipeline layout lists the set layouts a pipeline uses; at record time
// vkCmdBindDescriptorSets binds concrete sets to those slots.
//
// Descriptor sets are freed together with their pool (or by resetting it), so
// they are plain handles here.
//
// Push descriptors (core in Vulkan 1.4): instead of allocating a set and
// writing it, the writes are recorded directly into the command buffer with
// vkCmdPushDescriptorSet — like push constants, but for resources. No pool,
// no set lifetime to manage; ideal when the bound resources change per draw
// (e.g. one texture per map tile). The set layout must be created with
// VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT, and it can hold at
// most maxPushDescriptors descriptors (>= 32).

#include "vk/DeviceHandle.h"

#include <cstdint>
#include <vector>

namespace mc::vk {

using DescriptorSetLayout = DeviceHandle<VkDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
using DescriptorPool = DeviceHandle<VkDescriptorPool, vkDestroyDescriptorPool>;

DescriptorSetLayout createDescriptorSetLayout(VkDevice device,
                                              const std::vector<VkDescriptorSetLayoutBinding>& bindings,
                                              VkDescriptorSetLayoutCreateFlags flags = 0);

// maxSets: how many sets can be allocated in total. poolSizes: how many
// descriptors of each type, summed over all those sets.
DescriptorPool createDescriptorPool(VkDevice device, uint32_t maxSets,
                                    const std::vector<VkDescriptorPoolSize>& poolSizes);

VkDescriptorSet allocateDescriptorSet(VkDevice device, VkDescriptorPool pool,
                                      VkDescriptorSetLayout layout);

// Points `binding` of `set` at a uniform buffer range.
// Must not be called while a command buffer using the set is pending.
void writeUniformBuffer(VkDevice device, VkDescriptorSet set, uint32_t binding, VkBuffer buffer,
                        VkDeviceSize offset = 0, VkDeviceSize range = VK_WHOLE_SIZE);

// Points `binding` of `set` at an image view + sampler pair ("combined image
// sampler", Slang: Sampler2D). The image must be in `layout` when sampled.
void writeCombinedImageSampler(VkDevice device, VkDescriptorSet set, uint32_t binding,
                               VkImageView view, VkSampler sampler,
                               VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

} // namespace mc::vk
