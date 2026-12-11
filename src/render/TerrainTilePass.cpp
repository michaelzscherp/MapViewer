#include "render/TerrainTilePass.h"

#include "base/Log.h"
#include "render/Colormap.h"
#include "render/TileGeometry.h"
#include "vk/Shader.h"
#include "vk/Upload.h"

#include <algorithm>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>

namespace mc::render {

namespace {

// Push constants of shaders/terrain_tile.slang (std430).
struct TerrainPushConstants
{
    TileGeometry geometry;              // offset 0
    std::array<float, 2> valueRange;    // offset 24
    std::array<float, 2> uvOffset;      // offset 32: sub-rectangle of the texture
    std::array<float, 2> uvScale;       // offset 40
    std::array<float, 3> sunDirection;  // offset 48: std430 aligns float3 to 16
    float hillshadeStrength;            // offset 60: fits into the float3's slot
    float texelWorldSize;               // offset 64
    float northY;                       // offset 68
    float exaggeration;                 // offset 72
    float opacity;                      // offset 76; struct size rounds up to 16 (float3)
};
static_assert(sizeof(TerrainPushConstants) == 80);
static_assert(offsetof(TerrainPushConstants, valueRange) == 24);
static_assert(offsetof(TerrainPushConstants, uvOffset) == 32);
static_assert(offsetof(TerrainPushConstants, uvScale) == 40);
static_assert(offsetof(TerrainPushConstants, sunDirection) == 48);
static_assert(offsetof(TerrainPushConstants, hillshadeStrength) == 60);
static_assert(offsetof(TerrainPushConstants, texelWorldSize) == 64);
static_assert(offsetof(TerrainPushConstants, northY) == 68);
static_assert(offsetof(TerrainPushConstants, exaggeration) == 72);
static_assert(offsetof(TerrainPushConstants, opacity) == 76);

// Unit vector (east, north, up) pointing toward the sun.
std::array<float, 3> sunDirection(float azimuthDegrees, float altitudeDegrees)
{
    const float az = azimuthDegrees * std::numbers::pi_v<float> / 180.0f;   // clockwise from north
    const float alt = altitudeDegrees * std::numbers::pi_v<float> / 180.0f;
    return {std::cos(alt) * std::sin(az), std::cos(alt) * std::cos(az), std::sin(alt)};
}

constexpr VkShaderStageFlags kPushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

// Colormap range: deep ocean trenches reach -11 km, but -8 km .. 6 km keeps
// more LUT entries for the common heights; values outside are clamped.
constexpr float kMinHeight = -8000.0f;
constexpr float kMaxHeight = 6000.0f;

} // namespace

TerrainTilePass::TerrainTilePass(const vk::Device& device, const TileTextureStore& textures,
                                 std::filesystem::path shaderDir)
    : m_device(device)
    , m_textures(textures)
    , m_shaderDir(std::move(shaderDir))
    , m_valueRange{kMinHeight, kMaxHeight}
{
    const VkDevice dev = device.handle();

    // PUSH_DESCRIPTOR_BIT: sets of this layout are never allocated, only
    // pushed. (A pipeline layout may contain at most one such set.)
    m_setLayout = vk::createDescriptorSetLayout(dev, {
        {.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
        {.binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
    }, VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT);

    m_pipelineLayout = vk::createPipelineLayout(dev, {
        .setLayouts = {m_setLayout.handle()},
        .pushConstantRanges = {{.stageFlags = kPushStages, .offset = 0, .size = sizeof(TerrainPushConstants)}},
    });

    // Linear filtering of 32-bit float images is an optional format feature.
    const bool linear = vk::supportsLinearFiltering(device.physicalDevice().handle, VK_FORMAT_R32_SFLOAT);
    m_heightSampler = vk::createSampler(dev, {.filter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST});

    const auto lut = bakeColormap(elevationColormap(kMinHeight, kMaxHeight));
    m_colormap = vk::Image(device, {
        .extent = {static_cast<uint32_t>(lut.size()), 1},
        .format = VK_FORMAT_R8G8B8A8_SRGB,   // sampling decodes to linear
        .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    });
    vk::uploadToImage(device, m_colormap, std::as_bytes(std::span(lut)));
    m_colormapSampler = vk::createSampler(dev, {.filter = VK_FILTER_LINEAR});
}

void TerrainTilePass::createPipelines(VkFormat colorFormat)
{
    // One shader module, two fragment entry points; blend state differs per
    // pipeline (it is baked in, not dynamic).
    const vk::ShaderModule shader = vk::loadShaderModule(m_device.handle(), m_shaderDir / "terrain_tile.spv");
    const auto build = [&](const char* fragmentEntry, BlendMode blend) {
        return vk::GraphicsPipelineBuilder()
            .shaderStage(VK_SHADER_STAGE_VERTEX_BIT, shader.handle(), "vertexMain")
            .shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, shader.handle(), fragmentEntry)
            .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP)
            .colorFormat(colorFormat)
            .colorBlend(blendState(blend))
            .build(m_device.handle(), m_pipelineLayout.handle());
    };
    m_coloredPipeline = build("fragmentColored", BlendMode::Normal);
    m_shadePipeline = build("fragmentShade", BlendMode::Multiply2x);
    log::debug("Terrain tile pipelines created");
}

void TerrainTilePass::record(VkCommandBuffer cmd, const Camera2D& camera, const LayerDraw& layer) const
{
    const ElevationStyle& style = layer.elevation;
    const HillshadeStyle& shade = style.hillshade;
    const bool shadeOnly = style.mode == ElevationStyle::Mode::HillshadeOnly;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      shadeOnly ? m_shadePipeline.handle() : m_coloredPipeline.handle());

    const auto sun = sunDirection(shade.sunAzimuthDegrees, shade.sunAltitudeDegrees);

    // The colormap binding is the same for every tile; only binding 0 changes.
    const VkDescriptorImageInfo colormapInfo{
        .sampler = m_colormapSampler.handle(),
        .imageView = m_colormap.view(),
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    };

    for (const TileDraw& tile : layer.tiles) {
        const vk::Image* image = tile.texture ? m_textures.drawable(*tile.texture) : nullptr;
        if (!image)
            continue;   // no data (yet)
        const vk::Image& texture = *image;

        const VkDescriptorImageInfo heightInfo{
            .sampler = m_heightSampler.handle(),
            .imageView = texture.view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };
        // Same structs as vkUpdateDescriptorSets, but dstSet is ignored: the
        // driver copies the descriptors into the command buffer. Unlike an
        // updated set, nothing here must stay alive or unchanged after the
        // call — except the image and sampler themselves, until the GPU is done.
        const VkWriteDescriptorSet writes[] = {
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1,
             .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &heightInfo},
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 1,
             .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &colormapInfo},
        };
        vkCmdPushDescriptorSet(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelineLayout.handle(),
                               /*set=*/0, 2, writes);

        // Texel size of the *texture* (for a fallback ancestor larger than
        // the quad's own level): the quad covers uvScale of the texture width.
        const double texelWorldSize = tile.bounds.width() / (tile.uvScale[0] * texture.extent().width);

        const TerrainPushConstants push{
            .geometry = tileGeometry(camera, tile.bounds),
            .valueRange = m_valueRange,
            .uvOffset = tile.uvOffset,
            .uvScale = tile.uvScale,
            .sunDirection = sun,
            .hillshadeStrength = shade.enabled ? shade.strength : 0.0f,
            .texelWorldSize = static_cast<float>(texelWorldSize),
            .northY = static_cast<float>(tile.bounds.max.y),
            .exaggeration = shade.verticalExaggeration,
            .opacity = layer.opacity,
        };
        vkCmdPushConstants(cmd, m_pipelineLayout.handle(), kPushStages, 0, sizeof(push), &push);
        vkCmdDraw(cmd, /*vertexCount=*/4, /*instanceCount=*/1, 0, 0);
    }
}

} // namespace mc::render
