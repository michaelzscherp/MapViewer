#include "render/Renderer.h"

#include "base/Log.h"
#include "vk/Barriers.h"
#include "vk/VkCheck.h"

#include <cstring>
#include <vector>

namespace mc::render {

namespace {

bool isEmpty(VkExtent2D extent)
{
    return extent.width == 0 || extent.height == 0;
}

} // namespace

Renderer::Renderer(const vk::Device& device, VkSurfaceKHR surface, VkExtent2D framebufferExtent,
                   std::filesystem::path shaderDir)
    : m_device(device)
    , m_surface(surface)
    , m_shaderDir(std::move(shaderDir))
    , m_framebufferExtent(framebufferExtent)
    // 32 MiB staging = 128 tiles of 256 KiB in flight before back-pressure.
    , m_uploader(device, VkDeviceSize{32} << 20)
    // Members are initialized in declaration order: m_shaderDir comes first.
    , m_textures(device, m_uploader)
    , m_debugPass(device, m_shaderDir)
    , m_terrainPass(device, m_textures, m_shaderDir)
    , m_imageryPass(device, m_textures, m_shaderDir)
{
    const VkDevice dev = device.handle();

    for (Frame& frame : m_frames) {
        frame.commandPool = vk::createCommandPool(dev, device.queueFamilies().graphics,
                                                  VK_COMMAND_POOL_CREATE_TRANSIENT_BIT);
        frame.commandBuffer = vk::allocatePrimaryCommandBuffer(dev, frame.commandPool.handle());
        frame.imageAvailable = vk::createSemaphore(dev);
        // Signaled, so the very first wait in drawFrame() doesn't block forever.
        frame.inFlight = vk::createFence(dev, /*signaled=*/true);
    }

    createDescriptors();

    // Swapchain + pipelines are created by the first drawFrame().
}

Renderer::~Renderer()
{
    // Frames may still be executing on the GPU; their resources must not be
    // destroyed before that. (Member destructors run after this body.)
    m_device.waitIdle();
}

void Renderer::createDescriptors()
{
    const VkDevice dev = m_device.handle();

    // Type: set 0 has one uniform buffer at binding 0, read by the fragment shader.
    m_frameSetLayout = vk::createDescriptorSetLayout(dev, {{
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
    }});

    // Pool sized exactly: one frame set per frame in flight.
    m_descriptorPool = vk::createDescriptorPool(dev, kFramesInFlight, {
        {.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = kFramesInFlight},
    });

    for (Frame& frame : m_frames) {
        // HOST_VISIBLE + COHERENT: written by memcpy every frame, no flush needed.
        // (Heap 2 on this GPU is DEVICE_LOCAL + HOST_VISIBLE — the "BAR" window —
        // which would avoid reads over PCIe; VMA will pick such types later.)
        frame.uniformBuffer = vk::Buffer(m_device, sizeof(FrameUniforms),
                                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
                                             | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        // The set always points at this frame's buffer, so it is written once;
        // only the buffer *contents* change per frame.
        frame.descriptorSet = vk::allocateDescriptorSet(dev, m_descriptorPool.handle(),
                                                        m_frameSetLayout.handle());
        vk::writeUniformBuffer(dev, frame.descriptorSet, 0, frame.uniformBuffer.handle());
    }
}

void Renderer::setFramebufferExtent(VkExtent2D extent)
{
    if (extent.width != m_framebufferExtent.width || extent.height != m_framebufferExtent.height) {
        m_framebufferExtent = extent;
        m_swapchainOutOfDate = true;
    }
}

void Renderer::recreateSwapchain()
{
    // Simple and safe: wait until the GPU is done with everything, including
    // the old swapchain images. (Finer-grained: VK_EXT_swapchain_maintenance1.)
    m_device.waitIdle();

    const vk::SwapchainConfig config{.framebufferExtent = m_framebufferExtent};
    if (m_swapchain) {
        // Create the new one *before* destroying the old one, passing it as
        // oldSwapchain; the move assignment then destroys the old swapchain.
        vk::Swapchain newSwapchain(m_device, m_surface, config, m_swapchain->handle());
        m_swapchain = std::move(newSwapchain);
    } else {
        m_swapchain.emplace(m_device, m_surface, config);
    }
    m_swapchainOutOfDate = false;

    if (m_swapchain->format() != m_pipelineColorFormat)
        createPipelines(m_swapchain->format());
}

void Renderer::releaseTileTexture(TileTextureId id)
{
    // The most recently submitted frame (and possibly the one before) may
    // still sample this texture on the GPU: destroying it now would be a
    // use-after-free on the GPU (validation: "VkImage ... is in use").
    //
    // Which frame to attach it to: the one submitted last. Its fence is waited
    // on before its slot is reused, two frames from now; once that wait
    // returns, every earlier frame is done as well (the previous one's fence
    // was waited on a frame earlier). So the image outlives every frame that
    // could reference it — and not longer than necessary.
    TileTextureStore::Retired retired = m_textures.take(id);
    if (retired.ticket > m_completedUploads) {
        // Upload not finished (as far as we know): the copy engine may still
        // write to it. No frame used it, so only the upload matters.
        m_uploadGarbage.push_back(std::move(retired));
        return;
    }
    const uint32_t lastSubmitted = (m_frameIndex + kFramesInFlight - 1) % kFramesInFlight;
    m_frames[lastSubmitted].garbage.push_back(std::move(retired.image));
}

void Renderer::createPipelines(VkFormat colorFormat)
{
    m_debugPass.createPipeline(colorFormat);
    m_terrainPass.createPipelines(colorFormat);
    m_imageryPass.createPipelines(colorFormat);
    m_pipelineColorFormat = colorFormat;
}

void Renderer::drawFrame(const Camera2D& camera, std::span<const LayerDraw> layers)
{
    // Uploads: submit what was recorded since the last frame, then see what
    // has completed (non-blocking) and free what waited for that.
    m_uploader.flush();
    m_completedUploads = m_uploader.poll();
    std::erase_if(m_uploadGarbage, [&](const auto& r) { return r.ticket <= m_completedUploads; });

    if (isEmpty(m_framebufferExtent))
        return;   // minimized: nothing to render into
    if (!m_swapchain || m_swapchainOutOfDate)
        recreateSwapchain();

    const VkDevice dev = m_device.handle();
    Frame& frame = m_frames[m_frameIndex];
    const VkFence inFlight = frame.inFlight.handle();

    // 1. Wait until the GPU has finished the last frame that used these resources.
    VK_CHECK(vkWaitForFences(dev, 1, &inFlight, VK_TRUE, UINT64_MAX));

    //    That frame is done, so whatever was released while it was the most
    //    recent one can be destroyed now (see releaseTileTexture).
    frame.garbage.clear();

    // 2. Ask the presentation engine for a free image. Returns immediately with
    //    an index; imageAvailable is signaled once the image can be written.
    uint32_t imageIndex = 0;
    VkResult result = vkAcquireNextImageKHR(dev, m_swapchain->handle(), UINT64_MAX,
                                            frame.imageAvailable.handle(), VK_NULL_HANDLE, &imageIndex);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        // Nothing was acquired, the semaphore stays unsignaled: just retry next frame.
        m_swapchainOutOfDate = true;
        return;
    }
    VK_CHECK(result);   // VK_SUBOPTIMAL_KHR is a success code: render this frame anyway

    // 3. Reset the fence only now that we know we will submit. Resetting before
    //    an acquire that fails would leave it unsignaled -> next wait deadlocks.
    VK_CHECK(vkResetFences(dev, 1, &inFlight));

    // 4. Update this frame's uniforms. Safe only *after* the fence wait above:
    //    before it, the GPU might still be reading this buffer for the frame
    //    that used it kFramesInFlight frames ago.
    const FrameUniforms uniforms{
        .time = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_startTime).count(),
    };
    std::memcpy(frame.uniformBuffer.mapped(), &uniforms, sizeof(uniforms));

    // 5. Record. Resetting the pool resets all its command buffers at once.
    VK_CHECK(vkResetCommandPool(dev, frame.commandPool.handle(), 0));
    const uint64_t acquiredTicket = recordCommands(frame.commandBuffer, imageIndex, camera, layers);

    // 6. Submit: wait for the image, signal "render finished" for presentation
    //    and the fence for the CPU.
    std::vector<VkSemaphoreSubmitInfo> waitInfos{{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = frame.imageAvailable.handle(),
        // Only the color output has to wait for the image — vertex work etc. may
        // start earlier. The layout transition in recordCommands() is in the same
        // stage, so it also happens after the wait.
        .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
    }};
    if (acquiredTicket > 0) {
        // Cross-queue dependency: the uploads' release barriers (transfer
        // queue) must happen-before the acquire barriers recorded in this
        // command buffer. The CPU already saw the value reached, so this wait
        // never stalls — but only the semaphore makes the ordering formal
        // (and visible to synchronization validation).
        waitInfos.push_back({
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = m_uploader.timeline(),
            .value = acquiredTicket,
            .stageMask = vk::AsyncUploader::kAcquireWaitStage,
        });
    }
    const VkSemaphoreSubmitInfo signalInfo{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = m_swapchain->renderFinished(imageIndex),
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
    };
    const VkCommandBufferSubmitInfo commandInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = frame.commandBuffer,
    };
    const VkSubmitInfo2 submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = static_cast<uint32_t>(waitInfos.size()),
        .pWaitSemaphoreInfos = waitInfos.data(),
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &commandInfo,
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos = &signalInfo,
    };
    VK_CHECK(vkQueueSubmit2(m_device.graphicsQueue(), 1, &submitInfo, inFlight));

    // 7. Present once rendering has finished.
    const VkSemaphore renderFinished = m_swapchain->renderFinished(imageIndex);
    const VkSwapchainKHR swapchain = m_swapchain->handle();
    const VkPresentInfoKHR presentInfo{
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &renderFinished,
        .swapchainCount = 1,
        .pSwapchains = &swapchain,
        .pImageIndices = &imageIndex,
    };
    result = vkQueuePresentKHR(m_device.presentQueue(), &presentInfo);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        m_swapchainOutOfDate = true;
    else
        VK_CHECK(result);

    m_frameIndex = (m_frameIndex + 1) % kFramesInFlight;
}

uint64_t Renderer::recordCommands(VkCommandBuffer cmd, uint32_t imageIndex, const Camera2D& camera,
                                  std::span<const LayerDraw> layers)
{
    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,   // re-recorded every frame
    };
    VK_CHECK(vkBeginCommandBuffer(cmd, &beginInfo));

    // Take ownership of freshly uploaded textures. Barriers belong outside
    // the dynamic rendering scope (inside, only limited self-dependencies
    // are allowed).
    const uint64_t acquiredTicket = m_textures.acquireCompleted(cmd, m_completedUploads);

    const VkImage image = m_swapchain->image(imageIndex);

    // Barrier 1: UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL.
    //   UNDEFINED as old layout = "discard the previous contents" (we clear anyway).
    //   src: COLOR_ATTACHMENT_OUTPUT, the stage the acquire semaphore waits in;
    //        this chains the transition after the semaphore wait.
    //   dst: color attachment writes must wait for the transition.
    vk::transitionImage(cmd, {
        .image = image,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .srcStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccess = VK_ACCESS_2_NONE,
        .dstStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstAccess = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
    });

    // Dynamic rendering: attachments are given directly, no VkRenderPass/VkFramebuffer.
    // Background outside the map (linear values; the sRGB image encodes on write).
    const VkClearValue clear{.color = {{0.01f, 0.01f, 0.015f, 1.0f}}};

    const VkRenderingAttachmentInfo colorAttachment{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = m_swapchain->imageView(imageIndex),
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,     // clear at the start
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,   // keep the result (we present it)
        .clearValue = clear,
    };
    const VkRenderingInfo renderingInfo{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {.offset = {0, 0}, .extent = m_swapchain->extent()},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &colorAttachment,
    };
    vkCmdBeginRendering(cmd, &renderingInfo);

    // Dynamic state declared in the pipeline must be set before drawing.
    // Note: Vulkan's clip space has +Y pointing *down* (unlike OpenGL).
    const VkExtent2D extent = m_swapchain->extent();
    const VkViewport viewport{
        .x = 0.0f, .y = 0.0f,
        .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height),
        .minDepth = 0.0f, .maxDepth = 1.0f,
    };
    const VkRect2D scissor{.offset = {0, 0}, .extent = extent};
    // Dynamic state is command buffer state: it stays valid across pipeline
    // binds, as long as the bound pipelines declare it dynamic.
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Layers bottom to top: each one blends onto what is already there.
    for (const LayerDraw& layer : layers) {
        if (layer.drawMissingTiles)
            m_debugPass.record(cmd, camera, layer.tiles);   // tiles without data
        switch (layer.kind) {
        case LayerDraw::Kind::Elevation: m_terrainPass.record(cmd, camera, layer); break;
        case LayerDraw::Kind::Imagery: m_imageryPass.record(cmd, camera, layer); break;
        }
    }

    vkCmdEndRendering(cmd);

    // Barrier 2: COLOR_ATTACHMENT_OPTIMAL -> PRESENT_SRC_KHR.
    //   src: the color writes must be finished and made available.
    //   dst: nothing in this submission — presentation is ordered by the
    //        renderFinished semaphore, which waits for all prior work.
    vk::transitionImage(cmd, {
        .image = image,
        .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .srcStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccess = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStage = VK_PIPELINE_STAGE_2_NONE,
        .dstAccess = VK_ACCESS_2_NONE,
    });

    VK_CHECK(vkEndCommandBuffer(cmd));
    return acquiredTicket;
}

} // namespace mc::render
