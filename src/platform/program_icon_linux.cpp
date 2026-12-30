#include "vellumix/platform/program_icon.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::platform
{
    bool setProgramIcon(const std::filesystem::path&, std::span<const IconPicture>)
    {
        VLX_WARN("A program can not have its own icon on Linux yet");
        return false;
    }
} //namespace vlx::platform
