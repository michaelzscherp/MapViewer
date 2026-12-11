#pragma once

// mc::render::Renderer — owns the swapchain and drives the frame loop.
//
// Frames in flight: the CPU records frame N+1 while the GPU still renders
// frame N. Everything a frame writes to (command buffer, semaphores, fence) is
// therefore duplicated per frame in flight, and a fence tells us when a set of
// resources can be reused.
//
// Qt-free: the window only forwards size changes and calls drawFrame().

#include "render/Camera2D.h"
#include "render/FrameUniforms.h"
#include "render/ImageryTilePass.h"
#include "render/LayerDraw.h"
#include "render/TerrainTilePass.h"
#include "render/TileTextureStore.h"
#include "render/TileDebugPass.h"
#include "render/TileDraw.h"
#include "vk/AsyncUploader.h"
#include "vk/Buffer.h"
#include "vk/Commands.h"
#include "vk/Descriptors.h"
#include "vk/Device.h"
#include "vk/Pipeline.h"
#include "vk/Swapchain.h"
#include "vk/Sync.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace mc::render {

class Renderer
{
public:
    // 2 = CPU can be one frame ahead of the GPU. More adds latency, rarely throughput.
    static constexpr uint32_t kFramesInFlight = 2;

    // shaderDir: directory containing the compiled .spv files.
    Renderer(const vk::Device& device, VkSurfaceKHR surface, VkExtent2D framebufferExtent,
             std::filesystem::path shaderDir);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Window was resized: the swapchain is recreated before the next frame.
    void setFramebufferExtent(VkExtent2D extent);

    // Starts uploading a tile texture (tightly packed texels, row 0 = north)
    // on the transfer queue and returns the handle to put into
    // TileDraw::texture. Does not block. Until tileTextureReady(), the
    // texture is not drawn.
    TileTextureId uploadTileTexture(uint32_t width, uint32_t height, TileTextureFormat format,
                                    std::span<const std::byte> texels)
    {
        return m_textures.add(width, height, format, texels);
    }

    // Upload finished (as of the last frame): drawable from the next frame on.
    bool tileTextureReady(TileTextureId id) const { return m_textures.isReady(id, m_completedUploads); }

    // The texture is no longer drawn. Its handle may be reused right away;
    // the image itself is destroyed once neither a frame in flight nor its
    // upload can still use it.
    void releaseTileTexture(TileTextureId id);
    std::size_t tileTextureCount() const { return m_textures.count(); }

    // Renders and presents one frame as seen by `camera`: the layers bottom
    // to top. Skips if the window has zero size (minimized).
    void drawFrame(const Camera2D& camera, std::span<const LayerDraw> layers);

private:
    struct Frame
    {
        vk::CommandPool commandPool;     // one pool per frame: reset as a whole
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        vk::Semaphore imageAvailable;    // acquire -> submit
        vk::Fence inFlight;              // submit -> CPU (frame resources free again)

        // Written by the CPU every frame, read by the GPU while the frame
        // executes -> one copy per frame in flight.
        vk::Buffer uniformBuffer;        // FrameUniforms, host-visible + mapped
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;   // set 0 -> uniformBuffer

        // Deletion queue: resources released after this frame was recorded,
        // which it may still be using. Destroyed after the next wait on
        // inFlight, i.e. when the GPU has provably finished this frame.
        std::vector<vk::Image> garbage;
    };

    void recreateSwapchain();
    void createDescriptors();
    void createPipelines(VkFormat colorFormat);
    // Returns the highest upload ticket acquired in this command buffer (0 = none).
    uint64_t recordCommands(VkCommandBuffer cmd, uint32_t imageIndex, const Camera2D& camera,
                            std::span<const LayerDraw> layers);

    const vk::Device& m_device;
    VkSurfaceKHR m_surface;
    std::filesystem::path m_shaderDir;
    VkExtent2D m_framebufferExtent;
    bool m_swapchainOutOfDate = false;

    std::optional<vk::Swapchain> m_swapchain;

    // Per-frame uniforms (set 0). Not read by the tile shaders yet; kept for
    // time-dependent rendering (animations, weather time steps).
    vk::DescriptorSetLayout m_frameSetLayout;
    vk::DescriptorPool m_descriptorPool;

    // Pipelines are built for a color format (dynamic rendering), so they
    // are (re)created when a swapchain with a different format appears.
    VkFormat m_pipelineColorFormat = VK_FORMAT_UNDEFINED;

    // Declared before the passes that use it (initialization order).
    vk::AsyncUploader m_uploader;
    uint64_t m_completedUploads = 0;   // polled once per frame

    TileTextureStore m_textures;   // shared by the tile passes
    TileDebugPass m_debugPass;
    TerrainTilePass m_terrainPass;
    ImageryTilePass m_imageryPass;

    // Released textures whose upload was still running: destroyed by upload
    // ticket, not frame fence (no frame ever used them).
    std::vector<TileTextureStore::Retired> m_uploadGarbage;

    std::array<Frame, kFramesInFlight> m_frames;
    uint32_t m_frameIndex = 0;   // which Frame is used next (0 .. kFramesInFlight-1)

    std::chrono::steady_clock::time_point m_startTime = std::chrono::steady_clock::now();
};

} // namespace mc::render
