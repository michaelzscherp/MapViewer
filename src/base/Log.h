#pragma once

// Minimal Qt-free logging, usable from every layer (including src/vk).
//
//   mc::log::info("Selected GPU: {}", name);
//   mc::log::error("Swapchain creation failed: {}", reason);
//
// Formatting uses std::format, so arguments are type-checked at compile time.
// Each message is written with a single fputs() call, so lines from different
// threads (e.g. the validation layer callback) don't interleave.

#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace mc::log {

enum class Level { Debug, Info, Warning, Error };

constexpr std::string_view toString(Level level)
{
    switch (level) {
    case Level::Debug:   return "debug";
    case Level::Info:    return "info";
    case Level::Warning: return "warning";
    case Level::Error:   return "error";
    }
    return "?";
}

inline void write(Level level, std::string_view message)
{
    const std::string line = std::format("[{}] {}\n", toString(level), message);
    std::fputs(line.c_str(), stderr);
}

template <typename... Args>
void debug(std::format_string<Args...> fmt, Args&&... args)
{
    write(Level::Debug, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args)
{
    write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void warning(std::format_string<Args...> fmt, Args&&... args)
{
    write(Level::Warning, std::format(fmt, std::forward<Args>(args)...));
}

template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args)
{
    write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace mc::log
