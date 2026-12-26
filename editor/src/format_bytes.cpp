#include "format_bytes.hpp"

#include <format>

namespace vlx::editor
{
    std::string formatBytes(uint64_t bytes)
    {
        const double value = static_cast<double>(bytes);

        if(bytes >= 1024ull * 1024 * 1024)
            return std::format("{:.2f} GB", value / (1024.0 * 1024.0 * 1024.0));

        if(bytes >= 1024ull * 1024)
            return std::format("{:.1f} MB", value / (1024.0 * 1024.0));

        if(bytes >= 1024ull)
            return std::format("{:.1f} KB", value / 1024.0);

        return std::format("{} B", bytes);
    }
} //namespace vlx::editor
