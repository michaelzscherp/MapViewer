// Slang module: per-frame data, imported with `import frame;`
// Must match mc::render::FrameUniforms (src/render/FrameUniforms.h).
module frame;

public struct FrameUniforms
{
    public float time;   // seconds since start
};
