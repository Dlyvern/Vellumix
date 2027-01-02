#include "vellumix/platform/file_dialog.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::platform
{
    std::optional<std::filesystem::path> FileDialog::show(const Window&, Target target, const std::filesystem::path&) const
    {
        VLX_WARN("Choosing a {} is not possible on Linux yet", target == Target::Folder ? "folder" : "file");
        return std::nullopt;
    }
} //namespace vlx::platform
