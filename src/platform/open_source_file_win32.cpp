#include "vellumix/platform/open_source_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <array>
#include <system_error>

namespace vlx::platform
{
    bool openSourceFile(const std::filesystem::path& file)
    {
        std::error_code error;

        if(!std::filesystem::is_regular_file(file, error))
        {
            VLX_WARN("There is no file {}", core::toUtf8(file));
            return false;
        }

        std::array<wchar_t, 256> program{};
        DWORD length = static_cast<DWORD>(program.size());
        const bool hasProgram = SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_PROGID, L".cpp", L"open", program.data(), &length));

        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_NOASYNC | (hasProgram ? SEE_MASK_CLASSNAME : 0);
        info.lpFile = file.c_str();
        info.lpClass = hasProgram ? program.data() : nullptr;
        info.nShow = SW_SHOWNORMAL;

        if(ShellExecuteExW(&info))
            return true;

        VLX_ERROR("Failed to open {}, error {}", core::toUtf8(file), GetLastError());
        return false;
    }
} //namespace vlx::platform
