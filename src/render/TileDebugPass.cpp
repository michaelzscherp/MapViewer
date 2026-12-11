#include "render/TileDebugPass.h"

#include "base/Log.h"
#include "render/TileGeometry.h"
#include "vk/Shader.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mc::render {

namespace {

// Push constants of shaders/tile_debug.slang (std430).
struct DebugPushConstants
{
    TileGeometry geometry;   // offset 0
    uint32_t zoom;           // offset 24
    uint32_t padding;        // struct size rounds up to its 8-byte alignment
};
static_assert(sizeof(DebugPushConstants) == 32);
static_assert(offsetof(DebugPushConstants, zoom) == 24);

constexpr VkShaderStageFlags kPushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

} // namespace

TileDebugPass::TileDebugPass(const vk::Device& device, std::filesystem::path shaderDir)
    : m_device(device)
    , m_shaderDir(std::move(shaderDir))
{
    // No descriptor sets: everything the shader needs fits into push constants.
    m_pipelineLayout = vk::createPipelineLayout(device.handle(), {
        .pushConstantRanges = {{
            .stageFlags = kPushStages,
            .offset = 0,
            .size = sizeof(DebugPushConstants),
        }},
    });
}

void TileDebugPass::createPipeline(VkFormat colorFormat)
{
    const vk::ShaderModule shader = vk::loadShaderModule(m_device.handle(), m_shaderDir / "tile_debug.spv");
    // No vertexInput(): positions are generated from SV_VertexID.
    m_pipeline = vk::GraphicsPipelineBuilder()
                     .shaderStage(VK_SHADER_STAGE_VERTEX_BIT, shader.handle(), "vertexMain")
                     .shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, shader.handle(), "fragmentMain")
                     .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP)
                     .colorFormat(colorFormat)
                     .build(m_device.handle(), m_pipelineLayout.handle());
    log::debug("Tile debug pipeline created");
}

void TileDebugPass::record(VkCommandBuffer cmd, const Camera2D& camera,
                           std::span<const TileDraw> tiles) const
{
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline.handle());

    for (const TileDraw& tile : tiles) {
        if (tile.texture)
            continue;   // has data: drawn by the terrain pass
        const DebugPushConstants push{
            .geometry = tileGeometry(camera, tile.bounds),
            .zoom = tile.zoom,
            .padding = 0,
        };
        // Push constants are recorded into the command buffer: each draw sees
        // the values pushed before it. Cheap enough for hundreds of tiles.
        vkCmdPushConstants(cmd, m_pipelineLayout.handle(), kPushStages, 0, sizeof(push), &push);
        vkCmdDraw(cmd, /*vertexCount=*/4, /*instanceCount=*/1, 0, 0);
    }
}

} // namespace mc::render
