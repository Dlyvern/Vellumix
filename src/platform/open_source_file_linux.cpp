#include "vellumix/platform/open_source_file.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::platform
{
    bool openSourceFile(const std::filesystem::path&)
    {
        VLX_WARN("Opening a source file is not possible on Linux yet");
        return false;
    }
} //namespace vlx::platform
