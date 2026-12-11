#pragma once

// mc::render::TerrainTilePass — draws elevation tiles (R32_SFLOAT heights):
//
//   Colored         colormap x hillshading, blended "over" with the layer's
//                   opacity (usually the opaque base map)
//   HillshadeOnly   only the shading factor, multiplied onto the layers
//                   below (BlendMode::Multiply2x) — relief over satellite imagery
//
// Binding a different texture per draw uses *push descriptors*: the
// descriptor writes go straight into the command buffer before each draw
// (vkCmdPushDescriptorSet), like push constants. Compared to the classic way
// — a descriptor set per tile, allocated from a pool — there is nothing to
// allocate, track or free when tiles come and go.

#include "render/Camera2D.h"
#include "render/LayerDraw.h"
#include "render/TileTextureStore.h"
#include "vk/Descriptors.h"
#include "vk/Device.h"
#include "vk/Image.h"
#include "vk/Pipeline.h"

#include <array>
#include <filesystem>

namespace mc::render {

class TerrainTilePass
{
public:
    TerrainTilePass(const vk::Device& device, const TileTextureStore& textures, std::filesystem::path shaderDir);

    void createPipelines(VkFormat colorFormat);

    // Draws the layer's tiles that have a drawable texture. Viewport and
    // scissor must be set. layer.kind must be Elevation.
    void record(VkCommandBuffer cmd, const Camera2D& camera, const LayerDraw& layer) const;

private:
    const vk::Device& m_device;
    const TileTextureStore& m_textures;
    std::filesystem::path m_shaderDir;

    vk::DescriptorSetLayout m_setLayout;   // push descriptor set: heights + colormap
    vk::PipelineLayout m_pipelineLayout;
    vk::Pipeline m_coloredPipeline;        // BlendMode::Normal
    vk::Pipeline m_shadePipeline;          // BlendMode::Multiply2x

    vk::Sampler m_heightSampler;   // shared by all tiles
    vk::Image m_colormap;
    vk::Sampler m_colormapSampler;
    std::array<float, 2> m_valueRange;
};

} // namespace mc::render
