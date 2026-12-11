#include "data/TileDiskCache.h"

#include <algorithm>
#include <fstream>
#include <functional>
#include <system_error>
#include <thread>

namespace fs = std::filesystem;

namespace mc::data {

TileDiskCache::TileDiskCache(fs::path root, std::string extension)
    : m_root(std::move(root))
    , m_extension(std::move(extension))
{
}

fs::path TileDiskCache::path(const geo::TileId& tile) const
{
    return m_root / std::to_string(tile.z) / std::to_string(tile.x)
         / (std::to_string(tile.y) + "." + m_extension);
}

std::optional<std::vector<std::byte>> TileDiskCache::read(const geo::TileId& tile) const
{
    const fs::path file = path(tile);
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in)
        return std::nullopt;   // the usual miss

    const std::streamsize size = in.tellg();
    std::vector<std::byte> bytes(static_cast<std::size_t>(std::max<std::streamsize>(size, 0)));
    in.seekg(0);
    if (size <= 0 || !in.read(reinterpret_cast<char*>(bytes.data()), size))
        return std::nullopt;

    // LRU bookkeeping: mark as recently used. Failure is harmless (the file
    // might just have been pruned by another thread).
    std::error_code ec;
    fs::last_write_time(file, fs::file_time_type::clock::now(), ec);
    return bytes;
}

void TileDiskCache::write(const geo::TileId& tile, std::span<const std::byte> bytes) const
{
    const fs::path file = path(tile);
    fs::create_directories(file.parent_path());

    // Write to a temporary file next to the target, then rename: rename()
    // within one file system is atomic, so the target is either absent or
    // complete. The thread id keeps concurrent writers' temp files apart.
    const auto threadTag = std::hash<std::thread::id>{}(std::this_thread::get_id());
    const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp" + std::to_string(threadTag));
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out)
            throw fs::filesystem_error("cannot write tile cache file", temp,
                                       std::make_error_code(std::errc::io_error));
    }
    fs::rename(temp, file);
}

TileDiskCache::PruneResult TileDiskCache::prune(std::uintmax_t maxBytes) const
{
    struct Entry
    {
        fs::path path;
        std::uintmax_t size;
        fs::file_time_type time;
    };
    std::vector<Entry> entries;
    PruneResult result;

    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(m_root, ec); !ec && it != fs::end(it); it.increment(ec)) {
        if (!it->is_regular_file(ec))
            continue;
        const std::uintmax_t size = it->file_size(ec);
        const fs::file_time_type time = it->last_write_time(ec);
        if (ec)
            continue;
        entries.push_back({it->path(), size, time});
        result.bytesBefore += size;
    }
    result.bytesAfter = result.bytesBefore;
    if (result.bytesBefore <= maxBytes)
        return result;

    // Oldest (least recently used) first.
    std::ranges::sort(entries, {}, &Entry::time);
    const std::uintmax_t target = maxBytes / 10 * 8;
    for (const Entry& entry : entries) {
        if (result.bytesAfter <= target)
            break;
        if (fs::remove(entry.path, ec)) {
            result.bytesAfter -= entry.size;
            ++result.filesRemoved;
        }
    }
    return result;
}

} // namespace mc::data
