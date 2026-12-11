#pragma once

// How a layer is combined with what lies below it — fixed-function blending,
// so each mode is a separate pipeline (blend state is baked into pipelines).
//
// The swapchain is sRGB: blending happens on *linear* values (the hardware
// decodes dst, blends, encodes again), which is what makes these
// physically sensible.

#include <vulkan/vulkan.h>

namespace mc::render {

enum class BlendMode
{
    Normal,       // "over":   dst * (1 - a) + src * a
    Additive,     // "light":  dst + src * a          (e.g. night lights)
    Multiply2x,   // "shade":  dst * 2 * src          (src 0.5 = unchanged)
};

inline constexpr BlendMode kAllBlendModes[] = {BlendMode::Normal, BlendMode::Additive, BlendMode::Multiply2x};

const char* toString(BlendMode mode);

VkPipelineColorBlendAttachmentState blendState(BlendMode mode);

} // namespace mc::render
