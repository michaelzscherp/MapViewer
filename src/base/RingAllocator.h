#pragma once

// mc::RingAllocator — sub-allocates a fixed range [0, capacity) in FIFO order,
// for streaming data through a staging buffer.
//
// Every allocation is tagged with a "fence value" (e.g. a timeline semaphore
// value). Allocations are freed in order, all at once up to a completed value:
// release(completed) frees everything tagged <= completed. Because frees
// happen in allocation order, the live allocations are one contiguous span
// [tail, head) — possibly wrapping around the end:
//
//   not wrapped:  [....tail#######head......]   free: [head, end) + [0, tail)
//   wrapped:      [####head.........tail####]   free: [head, tail)
//
// A wrap leaves the unused bytes at the end as padding until the allocations
// before them are freed. Pure bookkeeping (no memory, no GPU): testable alone.

#include <cstdint>
#include <deque>
#include <optional>

namespace mc {

class RingAllocator
{
public:
    explicit RingAllocator(uint64_t capacity) : m_capacity(capacity) {}

    uint64_t capacity() const { return m_capacity; }
    bool empty() const { return m_live.empty(); }

    // Oldest live allocation's tag (what to wait for to free space).
    std::optional<uint64_t> oldestTag() const
    {
        return m_live.empty() ? std::nullopt : std::optional(m_live.front().tag);
    }

    // Offset of `size` bytes aligned to `alignment` (power of two), or nullopt
    // if there is no room right now.
    std::optional<uint64_t> allocate(uint64_t size, uint64_t alignment, uint64_t tag)
    {
        if (size == 0 || size > m_capacity)
            return std::nullopt;
        if (m_live.empty())
            m_head = m_tail = 0;   // everything free: start over at 0

        const uint64_t aligned = (m_head + alignment - 1) & ~(alignment - 1);
        std::optional<uint64_t> offset;
        // Live allocations have size > 0, so head == tail only when empty.
        if (m_head > m_tail || m_live.empty()) {
            // Not wrapped: room at the end, else wrap to the start. Strict <
            // at the start keeps head != tail while allocations are live.
            if (aligned + size <= m_capacity)
                offset = aligned;
            else if (size < m_tail)
                offset = 0;
        } else if (aligned + size < m_tail) {
            offset = aligned;   // wrapped: only the gap up to tail
        }
        if (!offset)
            return std::nullopt;

        m_head = *offset + size;
        m_live.push_back({*offset, tag});
        return offset;
    }

    // Frees all allocations tagged <= completed (in allocation order).
    void release(uint64_t completed)
    {
        while (!m_live.empty() && m_live.front().tag <= completed)
            m_live.pop_front();
        m_tail = m_live.empty() ? m_head : m_live.front().offset;
    }

private:
    struct Allocation
    {
        uint64_t offset;
        uint64_t tag;
    };

    uint64_t m_capacity;
    uint64_t m_head = 0;   // end of the newest allocation
    uint64_t m_tail = 0;   // start of the oldest live allocation
    std::deque<Allocation> m_live;
};

} // namespace mc
