#include "vellumix/platform/error_message.hpp"

#include "vellumix/core/log.hpp"

#include <cstdio>

namespace vlx::platform
{
    void showErrorMessage(const std::string& title, const std::string& text)
    {
        VLX_ERROR("{}", text);
        std::fprintf(stderr, "%s: %s\n", title.c_str(), text.c_str());
    }
} //namespace vlx::platform
