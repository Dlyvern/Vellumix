#include "vellumix/platform/file_dialog.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::platform
{
    std::optional<std::filesystem::path> FileDialog::open(const Window&) const
    {
        VLX_WARN("Choosing a file is not possible on Linux yet");
        return std::nullopt;
    }
} //namespace vlx::platform
