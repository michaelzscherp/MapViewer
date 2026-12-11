#pragma once

// mc::data::TileDiskCache — raw tile files (as downloaded) on disk:
// <root>/<z>/<x>/<y>.<ext>. A second session then needs no network for tiles
// seen before, and the cache size is bounded instead of "store everything".
//
// Eviction is LRU by file modification time: a read touches the file, and
// prune() deletes the oldest files once the cache exceeds its size limit.
//
// Thread safety: all methods may be called concurrently from worker threads,
// as long as the same tile isn't written twice at the same time (the loader
// never has two jobs for one tile). Writes are atomic (temp file + rename),
// so readers never see half-written files, not even after a crash.

#include "geo/TileGrid.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mc::data {

class TileDiskCache
{
public:
    // extension: file extension of the tiles, e.g. "png".
    TileDiskCache(std::filesystem::path root, std::string extension);

    const std::filesystem::path& root() const { return m_root; }

    // The cached file's bytes, or nullopt if not cached (or unreadable).
    std::optional<std::vector<std::byte>> read(const geo::TileId& tile) const;

    // Stores the bytes. Throws std::filesystem::filesystem_error on failure.
    void write(const geo::TileId& tile, std::span<const std::byte> bytes) const;

    struct PruneResult
    {
        std::size_t filesRemoved = 0;
        std::uintmax_t bytesBefore = 0;
        std::uintmax_t bytesAfter = 0;
    };
    // If the cache holds more than maxBytes, deletes the least recently used
    // files until it is below 80 % of maxBytes (hysteresis: not every new tile
    // triggers another prune).
    PruneResult prune(std::uintmax_t maxBytes) const;

private:
    std::filesystem::path path(const geo::TileId& tile) const;

    std::filesystem::path m_root;
    std::string m_extension;
};

} // namespace mc::data
