#include "raw_file.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

namespace vlx::platform
{
    RawFile::~RawFile()
    {
        if(isOpen())
            CloseHandle(reinterpret_cast<HANDLE>(m_file));
    }

    bool RawFile::create(const std::filesystem::path& path)
    {
        if(isOpen())
            return false;

        m_file = reinterpret_cast<intptr_t>(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        return isOpen();
    }

    bool RawFile::isOpen() const
    {
        return m_file != k_closed;
    }

    void RawFile::writeAt(uint64_t offset, std::string_view text)
    {
        if(!isOpen())
            return;

        OVERLAPPED position{};
        position.Offset = static_cast<DWORD>(offset);
        position.OffsetHigh = static_cast<DWORD>(offset >> 32);

        DWORD written{0};
        WriteFile(reinterpret_cast<HANDLE>(m_file), text.data(), static_cast<DWORD>(text.size()), &written, &position);
    }
} //namespace vlx::platform
