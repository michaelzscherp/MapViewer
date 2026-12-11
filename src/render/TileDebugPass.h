#pragma once

// mc::render::TileDebugPass — draws tiles without data (not loaded yet,
// failed) as checkerboards with outlines, tinted by zoom level.
//
// Pattern for drawing code: a pass owns its pipeline (+ layout) and records
// its commands into a command buffer the Renderer provides, inside the
// Renderer's dynamic rendering scope. The Renderer owns the frame loop,
// swapchain and synchronization; passes only add draws.

#include "render/Camera2D.h"
#include "render/TileDraw.h"
#include "vk/Device.h"
#include "vk/Pipeline.h"

#include <filesystem>
#include <span>

namespace mc::render {

class TileDebugPass
{
public:
    TileDebugPass(const vk::Device& device, std::filesystem::path shaderDir);

    // Pipelines are built for a color attachment format; call again when the
    // swapchain format changes.
    void createPipeline(VkFormat colorFormat);

    // Viewport and scissor must already be set (dynamic state).
    void record(VkCommandBuffer cmd, const Camera2D& camera, std::span<const TileDraw> tiles) const;

private:
    const vk::Device& m_device;
    std::filesystem::path m_shaderDir;
    vk::PipelineLayout m_pipelineLayout;
    vk::Pipeline m_pipeline;
};

} // namespace mc::render
