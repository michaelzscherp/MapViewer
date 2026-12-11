#pragma once

// mc::render::ImageryTilePass — draws color imagery tiles (R8G8B8A8_SRGB),
// e.g. satellite images, blended onto the layers below with the layer's
// blend mode and opacity. One pipeline per blend mode: blend state is part
// of the pipeline, so switching modes = binding another pipeline.

#include "render/BlendMode.h"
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

class ImageryTilePass
{
public:
    ImageryTilePass(const vk::Device& device, const TileTextureStore& textures, std::filesystem::path shaderDir);

    void createPipelines(VkFormat colorFormat);

    // layer.kind must be Imagery. Viewport and scissor must be set.
    void record(VkCommandBuffer cmd, const Camera2D& camera, const LayerDraw& layer) const;

private:
    const vk::Device& m_device;
    const TileTextureStore& m_textures;
    std::filesystem::path m_shaderDir;

    vk::DescriptorSetLayout m_setLayout;   // push descriptor set: the tile image
    vk::PipelineLayout m_pipelineLayout;
    std::array<vk::Pipeline, std::size(kAllBlendModes)> m_pipelines;   // indexed by BlendMode
    vk::Sampler m_sampler;
};

} // namespace mc::render
