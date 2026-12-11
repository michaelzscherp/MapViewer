#include "render/TileTextureStore.h"

#include <algorithm>
#include <stdexcept>

namespace mc::render {

namespace {

VkFormat vulkanFormat(TileTextureFormat format)
{
    switch (format) {
    case TileTextureFormat::Float32: return VK_FORMAT_R32_SFLOAT;
    case TileTextureFormat::Rgba8Srgb: return VK_FORMAT_R8G8B8A8_SRGB;
    }
    throw std::invalid_argument("unknown TileTextureFormat");
}

} // namespace

TileTextureStore::TileTextureStore(const vk::Device& device, vk::AsyncUploader& uploader)
    : m_device(device)
    , m_uploader(uploader)
{
}

TileTextureId TileTextureStore::add(uint32_t width, uint32_t height, TileTextureFormat format,
                                    std::span<const std::byte> texels)
{
    Slot slot;
    slot.image = vk::Image(m_device, {
        .extent = {width, height},
        .format = vulkanFormat(format),
        .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    });
    slot.ticket = m_uploader.uploadImage(slot.image, texels);   // checks the size

    if (!m_freeSlots.empty()) {
        const uint32_t index = m_freeSlots.back();
        m_freeSlots.pop_back();
        m_slots[index] = std::move(slot);
        return TileTextureId{index};
    }
    m_slots.push_back(std::move(slot));
    return TileTextureId{static_cast<uint32_t>(m_slots.size() - 1)};
}

uint64_t TileTextureStore::acquireCompleted(VkCommandBuffer cmd, uint64_t completedTicket)
{
    // A linear scan over the slots per frame — negligible for a few thousand.
    uint64_t maxTicket = 0;
    for (Slot& slot : m_slots) {
        if (slot.image.handle() == VK_NULL_HANDLE || slot.acquired || slot.ticket > completedTicket)
            continue;
        m_uploader.recordAcquire(cmd, slot.image.handle());
        slot.acquired = true;
        maxTicket = std::max(maxTicket, slot.ticket);
    }
    return maxTicket;
}

TileTextureStore::Retired TileTextureStore::take(TileTextureId id)
{
    Slot& slot = m_slots.at(id.index);
    if (slot.image.handle() == VK_NULL_HANDLE)
        throw std::logic_error("TileTextureStore::take: slot is empty");
    Retired retired{std::move(slot.image), slot.ticket};
    slot = Slot{};   // moved-from state isn't guaranteed empty: make it explicit
    m_freeSlots.push_back(id.index);
    return retired;
}

} // namespace mc::render
