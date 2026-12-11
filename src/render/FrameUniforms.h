#pragma once

// Per-frame shader data (uniform buffer, set 0 / binding 0).
// Must match FrameUniforms in shaders/lib/frame.slang.
//
// Uniform buffers use std140 layout. Its rules are stricter than C++'s:
// vec3/float3 are aligned to 16 bytes, array elements are padded to 16 bytes,
// and the struct size is rounded up to 16. Keep members as float/float2/float4
// in std140-friendly order, pad explicitly, and check with static_assert.

#include <cstddef>

namespace mc::render {

struct FrameUniforms
{
    float time = 0.0f;       // offset 0
    float padding[3] = {};   // std140 rounds the struct size up to 16 bytes
};
static_assert(sizeof(FrameUniforms) == 16);
static_assert(offsetof(FrameUniforms, time) == 0);

} // namespace mc::render
