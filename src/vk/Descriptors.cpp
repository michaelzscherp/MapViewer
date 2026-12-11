#include "vk/Descriptors.h"

#include "vk/VkCheck.h"

namespace mc::vk {

DescriptorSetLayout createDescriptorSetLayout(VkDevice device,
                                              const std::vector<VkDescriptorSetLayoutBinding>& bindings,
                                              VkDescriptorSetLayoutCreateFlags flags)
{
    const VkDescriptorSetLayoutCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .flags = flags,
        .bindingCount = static_cast<uint32_t>(bindings.size()),
        .pBindings = bindings.data(),
    };
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorSetLayout(device, &info, nullptr, &layout));
    return DescriptorSetLayout(device, layout);
}

DescriptorPool createDescriptorPool(VkDevice device, uint32_t maxSets,
                                    const std::vector<VkDescriptorPoolSize>& poolSizes)
{
    const VkDescriptorPoolCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        // No FREE_DESCRIPTOR_SET_BIT: sets live as long as the pool, which
        // lets the driver use a simple linear allocator.
        .maxSets = maxSets,
        .poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
        .pPoolSizes = poolSizes.data(),
    };
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorPool(device, &info, nullptr, &pool));
    return DescriptorPool(device, pool);
}

VkDescriptorSet allocateDescriptorSet(VkDevice device, VkDescriptorPool pool,
                                      VkDescriptorSetLayout layout)
{
    const VkDescriptorSetAllocateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &layout,
    };
    VkDescriptorSet set = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateDescriptorSets(device, &info, &set));
    return set;
}

void writeUniformBuffer(VkDevice device, VkDescriptorSet set, uint32_t binding, VkBuffer buffer,
                        VkDeviceSize offset, VkDeviceSize range)
{
    const VkDescriptorBufferInfo bufferInfo{.buffer = buffer, .offset = offset, .range = range};
    const VkWriteDescriptorSet write{
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = set,
        .dstBinding = binding,
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo = &bufferInfo,
    };
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

void writeCombinedImageSampler(VkDevice device, VkDescriptorSet set, uint32_t binding,
                               VkImageView view, VkSampler sampler, VkImageLayout layout)
{
    const VkDescriptorImageInfo imageInfo{.sampler = sampler, .imageView = view, .imageLayout = layout};
    const VkWriteDescriptorSet write{
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = set,
        .dstBinding = binding,
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &imageInfo,
    };
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

} // namespace mc::vk
