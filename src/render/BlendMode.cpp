#include "render/BlendMode.h"

namespace mc::render {

const char* toString(BlendMode mode)
{
    switch (mode) {
    case BlendMode::Normal: return "Normal";
    case BlendMode::Additive: return "Additive";
    case BlendMode::Multiply2x: return "Multiply 2x";
    }
    return "?";
}

VkPipelineColorBlendAttachmentState blendState(BlendMode mode)
{
    VkPipelineColorBlendAttachmentState state{
        .blendEnable = VK_TRUE,
        .colorBlendOp = VK_BLEND_OP_ADD,
        // Alpha of the (opaque) swapchain stays as it is.
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                        | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    switch (mode) {
    case BlendMode::Normal:
        state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    case BlendMode::Additive:
        state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        break;
    case BlendMode::Multiply2x:
        // src * dst + dst * src = 2 * src * dst. Plain multiply (src * dst)
        // could only darken: fragment outputs to a UNORM/sRGB attachment are
        // clamped to [0, 1] before blending. With the factor 2, the shader
        // writes shade / 2, and shades up to 2 can also brighten.
        state.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
        break;
    }
    return state;
}

} // namespace mc::render
