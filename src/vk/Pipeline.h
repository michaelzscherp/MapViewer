#pragma once

// Pipelines.
//
// A graphics pipeline bakes shaders + nearly all fixed-function state into
// one immutable object, compiled by the driver at creation time. Drawing then
// never triggers hidden shader recompiles (unlike OpenGL's state patching).
// The price: state is fixed at creation. Parts declared *dynamic* (here:
// viewport + scissor) are set per command buffer instead.
//
// The pipeline layout describes the *interface* to resources: descriptor set
// layouts and push constant ranges. Pipelines sharing a layout can share bound
// resources.

#include "vk/DeviceHandle.h"

#include <optional>
#include <string>
#include <vector>

namespace mc::vk {

using PipelineLayout = DeviceHandle<VkPipelineLayout, vkDestroyPipelineLayout>;
using Pipeline = DeviceHandle<VkPipeline, vkDestroyPipeline>;

struct PipelineLayoutDesc
{
    std::vector<VkDescriptorSetLayout> setLayouts;
    std::vector<VkPushConstantRange> pushConstantRanges;
};

PipelineLayout createPipelineLayout(VkDevice device, const PipelineLayoutDesc& desc = {});

// Builds a graphics pipeline for dynamic rendering.
//
// Defaults (only state that differs needs to be set):
//   - triangle list, no primitive restart
//   - no vertex buffers (e.g. positions generated from SV_VertexID)
//   - viewport + scissor dynamic, one each
//   - filled polygons, no culling, counter-clockwise front faces, no depth bias
//   - no multisampling
//   - no depth/stencil attachment
//   - one color attachment (set colorFormat!), no blending, writes RGBA
class GraphicsPipelineBuilder
{
public:
    GraphicsPipelineBuilder& shaderStage(VkShaderStageFlagBits stage, VkShaderModule module,
                                         std::string entryPoint);
    // Vertex buffer layout. Bindings = buffers (stride, per-vertex/instance),
    // attributes = what the shader reads (location, format, offset in binding).
    GraphicsPipelineBuilder& vertexInput(std::vector<VkVertexInputBindingDescription> bindings,
                                         std::vector<VkVertexInputAttributeDescription> attributes);
    GraphicsPipelineBuilder& topology(VkPrimitiveTopology topology);
    GraphicsPipelineBuilder& polygonMode(VkPolygonMode mode);
    GraphicsPipelineBuilder& cullMode(VkCullModeFlags mode, VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE);
    GraphicsPipelineBuilder& colorFormat(VkFormat format);

    // Classic "over" blending for straight (non-premultiplied) alpha:
    //   rgb = src.rgb * src.a + dst.rgb * (1 - src.a)
    GraphicsPipelineBuilder& alphaBlending();

    // Any fixed-function blend equation (per color attachment):
    //   color = src.rgb * srcColorBlendFactor  <op>  dst.rgb * dstColorBlendFactor
    // Blending is fixed-function hardware: shaders can't read the attachment
    // they write to (without extensions), so this is how "combine with what
    // is already there" works.
    GraphicsPipelineBuilder& colorBlend(const VkPipelineColorBlendAttachmentState& state);

    Pipeline build(VkDevice device, VkPipelineLayout layout) const;

private:
    struct Stage
    {
        VkShaderStageFlagBits stage;
        VkShaderModule module;
        std::string entryPoint;   // owned here: create-info only stores a pointer
    };

    std::vector<Stage> m_stages;
    std::vector<VkVertexInputBindingDescription> m_vertexBindings;
    std::vector<VkVertexInputAttributeDescription> m_vertexAttributes;
    VkPrimitiveTopology m_topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPolygonMode m_polygonMode = VK_POLYGON_MODE_FILL;
    VkCullModeFlags m_cullMode = VK_CULL_MODE_NONE;
    VkFrontFace m_frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    VkFormat m_colorFormat = VK_FORMAT_UNDEFINED;
    std::optional<VkPipelineColorBlendAttachmentState> m_blend;   // none = blending off
};

} // namespace mc::vk
