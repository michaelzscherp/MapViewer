#include "render/RenderRequirements.h"

namespace mc::render {

vk::DeviceRequirements deviceRequirements(VkSurfaceKHR presentSurface)
{
    return vk::DeviceRequirements{
        .minApiVersion = VK_API_VERSION_1_4,
        .extensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,          // presenting to a window
        },
        .features = {
            MC_VK_FEATURE(v13.dynamicRendering),     // render without VkRenderPass/VkFramebuffer
            MC_VK_FEATURE(v13.synchronization2),     // vkCmdPipelineBarrier2, vkQueueSubmit2
            MC_VK_FEATURE(v12.timelineSemaphore),    // later: async uploads, CPU<->GPU sync
            MC_VK_FEATURE(v11.shaderDrawParameters), // Slang SV_VertexID -> gl_VertexIndex - BaseVertex
            // Slang compiles `discard` to OpDemoteToHelperInvocation (not OpKill):
            // the pixel keeps running as a helper, so neighbors still get valid
            // derivatives for texture filtering.
            MC_VK_FEATURE(v13.shaderDemoteToHelperInvocation),
            // vkCmdPushDescriptorSet: core in 1.4 and always supported there,
            // but like every feature it must still be enabled to be used.
            MC_VK_FEATURE(v14.pushDescriptor),
        },
        .presentSurface = presentSurface,
    };
}

} // namespace mc::render
