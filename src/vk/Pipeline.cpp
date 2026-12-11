#include "vk/Pipeline.h"

#include "vk/VkCheck.h"

#include <stdexcept>

namespace mc::vk {

PipelineLayout createPipelineLayout(VkDevice device, const PipelineLayoutDesc& desc)
{
    const VkPipelineLayoutCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = static_cast<uint32_t>(desc.setLayouts.size()),
        .pSetLayouts = desc.setLayouts.data(),
        .pushConstantRangeCount = static_cast<uint32_t>(desc.pushConstantRanges.size()),
        .pPushConstantRanges = desc.pushConstantRanges.data(),
    };
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(device, &info, nullptr, &layout));
    return PipelineLayout(device, layout);
}

// --- GraphicsPipelineBuilder --------------------------------------------------

GraphicsPipelineBuilder& GraphicsPipelineBuilder::shaderStage(VkShaderStageFlagBits stage,
                                                              VkShaderModule module,
                                                              std::string entryPoint)
{
    m_stages.push_back(Stage{stage, module, std::move(entryPoint)});
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::vertexInput(
    std::vector<VkVertexInputBindingDescription> bindings,
    std::vector<VkVertexInputAttributeDescription> attributes)
{
    m_vertexBindings = std::move(bindings);
    m_vertexAttributes = std::move(attributes);
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::topology(VkPrimitiveTopology topology)
{
    m_topology = topology;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::polygonMode(VkPolygonMode mode)
{
    m_polygonMode = mode;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::cullMode(VkCullModeFlags mode, VkFrontFace frontFace)
{
    m_cullMode = mode;
    m_frontFace = frontFace;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::colorFormat(VkFormat format)
{
    m_colorFormat = format;
    return *this;
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::alphaBlending()
{
    return colorBlend({
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                        | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    });
}

GraphicsPipelineBuilder& GraphicsPipelineBuilder::colorBlend(const VkPipelineColorBlendAttachmentState& state)
{
    m_blend = state;
    return *this;
}

Pipeline GraphicsPipelineBuilder::build(VkDevice device, VkPipelineLayout layout) const
{
    if (m_stages.empty())
        throw std::logic_error("GraphicsPipelineBuilder: no shader stages");
    if (m_colorFormat == VK_FORMAT_UNDEFINED)
        throw std::logic_error("GraphicsPipelineBuilder: color format not set");

    // --- Programmable stages -------------------------------------------------
    std::vector<VkPipelineShaderStageCreateInfo> stages;
    for (const Stage& s : m_stages) {
        stages.push_back(VkPipelineShaderStageCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = s.stage,
            .module = s.module,
            .pName = s.entryPoint.c_str(),   // one .spv can contain several entry points
        });
    }

    // --- Fixed-function state, in pipeline order -----------------------------

    // Vertex input: which vertex buffers / attributes feed the vertex shader.
    const VkPipelineVertexInputStateCreateInfo vertexInput{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = static_cast<uint32_t>(m_vertexBindings.size()),
        .pVertexBindingDescriptions = m_vertexBindings.data(),
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(m_vertexAttributes.size()),
        .pVertexAttributeDescriptions = m_vertexAttributes.data(),
    };

    const VkPipelineInputAssemblyStateCreateInfo inputAssembly{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = m_topology,
        .primitiveRestartEnable = VK_FALSE,
    };

    // Only the *counts* are fixed; the actual rectangles are set while recording
    // (dynamic state), so the pipeline survives window resizes.
    const VkPipelineViewportStateCreateInfo viewport{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };

    const VkPipelineRasterizationStateCreateInfo rasterization{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .depthClampEnable = VK_FALSE,
        .rasterizerDiscardEnable = VK_FALSE,
        .polygonMode = m_polygonMode,
        .cullMode = m_cullMode,
        .frontFace = m_frontFace,
        .depthBiasEnable = VK_FALSE,
        .lineWidth = 1.0f,   // must be 1.0 unless the wideLines feature is enabled
    };

    const VkPipelineMultisampleStateCreateInfo multisample{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };

    // No depth attachment: depth testing off (zero-initialized = all disabled).
    const VkPipelineDepthStencilStateCreateInfo depthStencil{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};

    // Blending per color attachment.
    const VkPipelineColorBlendAttachmentState blendAttachment = m_blend.value_or(VkPipelineColorBlendAttachmentState{
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                        | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    });
    const VkPipelineColorBlendStateCreateInfo colorBlend{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blendAttachment,
    };

    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamicState{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = static_cast<uint32_t>(std::size(dynamicStates)),
        .pDynamicStates = dynamicStates,
    };

    // Dynamic rendering: instead of a VkRenderPass, the pipeline only declares
    // the *formats* of the attachments it will render into.
    const VkPipelineRenderingCreateInfo renderingInfo{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &m_colorFormat,
    };

    const VkGraphicsPipelineCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &renderingInfo,
        .stageCount = static_cast<uint32_t>(stages.size()),
        .pStages = stages.data(),
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState = &viewport,
        .pRasterizationState = &rasterization,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depthStencil,
        .pColorBlendState = &colorBlend,
        .pDynamicState = &dynamicState,
        .layout = layout,
        .renderPass = VK_NULL_HANDLE,   // dynamic rendering
    };

    // VK_NULL_HANDLE = no pipeline cache. A cache (saved to disk) would make
    // later startups skip the driver's shader compilation.
    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
    return Pipeline(device, pipeline);
}

} // namespace mc::vk
