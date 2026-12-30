#include "vellumix/platform/error_message.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

namespace vlx::platform
{
    void showErrorMessage(const std::string& title, const std::string& text)
    {
        VLX_ERROR("{}", text);
        MessageBoxW(nullptr, core::fromUtf8(text).c_str(), core::fromUtf8(title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    }
} //namespace vlx::platform
