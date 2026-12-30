#include "vellumix/platform/process.hpp"

namespace vlx::platform
{
    std::filesystem::path getExecutableDirectory()
    {
        return getExecutablePath().parent_path();
    }
} //namespace vlx::platform
