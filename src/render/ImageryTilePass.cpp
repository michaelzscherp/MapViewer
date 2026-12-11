#include "render/ImageryTilePass.h"

#include "base/Log.h"
#include "render/TileGeometry.h"
#include "vk/Shader.h"

#include <cstddef>

namespace mc::render {

namespace {

// Push constants of shaders/imagery_tile.slang (std430).
struct ImageryPushConstants
{
    TileGeometry geometry;           // offset 0
    std::array<float, 2> uvOffset;   // offset 24
    std::array<float, 2> uvScale;    // offset 32
    float opacity;                   // offset 40
    float padding;                   // struct size rounds up to 8 (float2 alignment)
};
static_assert(sizeof(ImageryPushConstants) == 48);
static_assert(offsetof(ImageryPushConstants, uvOffset) == 24);
static_assert(offsetof(ImageryPushConstants, uvScale) == 32);
static_assert(offsetof(ImageryPushConstants, opacity) == 40);

constexpr VkShaderStageFlags kPushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

} // namespace

ImageryTilePass::ImageryTilePass(const vk::Device& device, const TileTextureStore& textures,
                                 std::filesystem::path shaderDir)
    : m_device(device)
    , m_textures(textures)
    , m_shaderDir(std::move(shaderDir))
{
    const VkDevice dev = device.handle();
    m_setLayout = vk::createDescriptorSetLayout(dev, {
        {.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
    }, VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT);
    m_pipelineLayout = vk::createPipelineLayout(dev, {
        .setLayouts = {m_setLayout.handle()},
        .pushConstantRanges = {{.stageFlags = kPushStages, .offset = 0, .size = sizeof(ImageryPushConstants)}},
    });
    // 8-bit sRGB textures always support linear filtering.
    m_sampler = vk::createSampler(dev, {.filter = VK_FILTER_LINEAR});
}

void ImageryTilePass::createPipelines(VkFormat colorFormat)
{
    const vk::ShaderModule shader = vk::loadShaderModule(m_device.handle(), m_shaderDir / "imagery_tile.spv");
    for (BlendMode mode : kAllBlendModes) {
        m_pipelines[static_cast<std::size_t>(mode)] =
            vk::GraphicsPipelineBuilder()
                .shaderStage(VK_SHADER_STAGE_VERTEX_BIT, shader.handle(), "vertexMain")
                .shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, shader.handle(), "fragmentMain")
                .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP)
                .colorFormat(colorFormat)
                .colorBlend(blendState(mode))
                .build(m_device.handle(), m_pipelineLayout.handle());
    }
    log::debug("Imagery tile pipelines created");
}

void ImageryTilePass::record(VkCommandBuffer cmd, const Camera2D& camera, const LayerDraw& layer) const
{
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      m_pipelines[static_cast<std::size_t>(layer.imagery.blend)].handle());

    for (const TileDraw& tile : layer.tiles) {
        const vk::Image* image = tile.texture ? m_textures.drawable(*tile.texture) : nullptr;
        if (!image)
            continue;   // no data (yet)

        const VkDescriptorImageInfo imageInfo{
            .sampler = m_sampler.handle(),
            .imageView = image->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };
        const VkWriteDescriptorSet write{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &imageInfo,
        };
        vkCmdPushDescriptorSet(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelineLayout.handle(), 0, 1, &write);

        const ImageryPushConstants push{
            .geometry = tileGeometry(camera, tile.bounds),
            .uvOffset = tile.uvOffset,
            .uvScale = tile.uvScale,
            .opacity = layer.opacity,
            .padding = 0.0f,
        };
        vkCmdPushConstants(cmd, m_pipelineLayout.handle(), kPushStages, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 4, 1, 0, 0);
    }
}

} // namespace mc::render
