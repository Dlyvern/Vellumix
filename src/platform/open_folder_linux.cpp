#include "vellumix/platform/open_folder.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::platform
{
    bool openFolder(const std::filesystem::path&)
    {
        VLX_WARN("Opening a folder is not possible on Linux yet");
        return false;
    }
} //namespace vlx::platform
