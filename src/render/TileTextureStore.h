#pragma once

// mc::render::TileTextureStore — all tile textures, of every layer, in slots
// addressed by TileTextureId. Freed slots are reused.
//
// Life of a texture:
//   add()              image created, upload recorded (vk::AsyncUploader)
//   ready              its upload ticket has completed (isReady)
//   acquired           the graphics queue took ownership (acquireCompleted,
//                      first frame after ready) -> drawable()
//   take()             removed from its slot; the Renderer destroys it once
//                      neither its upload nor a frame in flight can use it.

#include "render/TileDraw.h"
#include "vk/AsyncUploader.h"
#include "vk/Device.h"
#include "vk/Image.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mc::render {

enum class TileTextureFormat
{
    Float32,     // R32_SFLOAT: scalar data, e.g. heights in meters
    Rgba8Srgb,   // R8G8B8A8_SRGB: color imagery (decoded to linear when sampled)
};

class TileTextureStore
{
public:
    TileTextureStore(const vk::Device& device, vk::AsyncUploader& uploader);

    // Starts uploading tightly packed texels; does not block.
    TileTextureId add(uint32_t width, uint32_t height, TileTextureFormat format, std::span<const std::byte> texels);

    bool isReady(TileTextureId id, uint64_t completedTicket) const
    {
        return m_slots.at(id.index).ticket <= completedTicket;
    }

    // Records the graphics-queue acquire barriers for textures whose upload
    // has completed. Returns the highest ticket acquired (0 = none): the
    // submit must wait for it on the uploader's timeline. Outside rendering.
    uint64_t acquireCompleted(VkCommandBuffer cmd, uint64_t completedTicket);

    // The image if it may be sampled in this frame (acquired), else nullptr.
    const vk::Image* drawable(TileTextureId id) const
    {
        const Slot& slot = m_slots.at(id.index);
        return slot.acquired ? &slot.image : nullptr;
    }

    struct Retired
    {
        vk::Image image;
        uint64_t ticket = 0;   // upload ticket (the upload may still be running)
    };
    Retired take(TileTextureId id);

    std::size_t count() const { return m_slots.size() - m_freeSlots.size(); }

private:
    struct Slot
    {
        vk::Image image;         // empty = free slot
        uint64_t ticket = 0;
        bool acquired = false;   // ownership acquired by the graphics queue
    };

    const vk::Device& m_device;
    vk::AsyncUploader& m_uploader;
    std::vector<Slot> m_slots;   // indexed by TileTextureId::index
    std::vector<uint32_t> m_freeSlots;
};

} // namespace mc::render
