#include "vellumix/platform/program_icon.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shlobj.h>

#include <chrono>
#include <cstddef>
#include <thread>

namespace vlx::platform
{
    static constexpr size_t k_channels = 4;
    static constexpr WORD k_bitsPerPixel = 32;

    template<typename T>
    static void append(std::vector<uint8_t>& bytes, T value)
    {
        const auto* first = reinterpret_cast<const uint8_t*>(&value);
        bytes.insert(bytes.end(), first, first + sizeof(T));
    }

    static std::vector<uint8_t> makeImage(const IconPicture& picture)
    {
        constexpr uint8_t k_halfVisible = 128;
        constexpr size_t k_bitsPerRowStep = 32;

        const size_t side = picture.side;
        const size_t maskRow = (side + k_bitsPerRowStep - 1) / k_bitsPerRowStep * sizeof(uint32_t);

        BITMAPINFOHEADER header{};
        header.biSize = sizeof(header);
        header.biWidth = static_cast<LONG>(side);
        header.biHeight = static_cast<LONG>(side * 2);
        header.biPlanes = 1;
        header.biBitCount = k_bitsPerPixel;
        header.biCompression = BI_RGB;

        std::vector<uint8_t> image;
        image.reserve(sizeof(header) + side * (side * k_channels + maskRow));
        append(image, header);

        for(size_t y = side; y-- > 0;)
        {
            for(size_t x = 0; x < side; ++x)
            {
                const uint8_t* pixel = &picture.pixels[(y * side + x) * k_channels];
                image.insert(image.end(), {pixel[2], pixel[1], pixel[0], pixel[3]});
            }
        }

        for(size_t y = side; y-- > 0;)
        {
            std::vector<uint8_t> mask(maskRow);

            for(size_t x = 0; x < side; ++x)
            {
                if(picture.pixels[(y * side + x) * k_channels + 3] < k_halfVisible)
                    mask[x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
            }

            image.insert(image.end(), mask.begin(), mask.end());
        }

        return image;
    }

    static DWORD writeIcon(const std::filesystem::path& program, std::span<std::vector<uint8_t>> images, std::vector<uint8_t>& directory)
    {
        constexpr const wchar_t* k_iconNameOfGlfw = L"GLFW_ICON";
        constexpr WORD k_language = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
        const auto directoryType = reinterpret_cast<LPCWSTR>(RT_GROUP_ICON);
        const auto imageType = reinterpret_cast<LPCWSTR>(RT_ICON);

        const HANDLE update = BeginUpdateResourceW(program.c_str(), FALSE);

        if(!update)
            return GetLastError();

        bool written = UpdateResourceW(update, directoryType, k_iconNameOfGlfw, k_language, directory.data(), static_cast<DWORD>(directory.size())) != FALSE;

        for(size_t i = 0; written && i < images.size(); ++i)
            written = UpdateResourceW(update, imageType, MAKEINTRESOURCEW(i + 1), k_language, images[i].data(), static_cast<DWORD>(images[i].size())) != FALSE;

        const DWORD error = written ? ERROR_SUCCESS : GetLastError();

        if(!EndUpdateResourceW(update, written ? FALSE : TRUE) && written)
            return GetLastError();

        return error;
    }

    bool setProgramIcon(const std::filesystem::path& program, std::span<const IconPicture> pictures)
    {
        constexpr WORD k_iconType = 1;
        constexpr uint32_t k_largestSide = 256;
        constexpr int k_attemptsWhileVirusScannerReads = 10;
        constexpr std::chrono::milliseconds k_pause(100);

        std::vector<std::vector<uint8_t>> images;
        std::vector<uint8_t> directory;
        append(directory, WORD{0});
        append(directory, k_iconType);
        append(directory, static_cast<WORD>(pictures.size()));

        for(const IconPicture& picture : pictures)
        {
            if(picture.side == 0 || picture.side > k_largestSide || picture.pixels.size() != size_t{picture.side} * picture.side * k_channels)
            {
                VLX_ERROR("Invalid icon picture: side {} with {} bytes", picture.side, picture.pixels.size());
                return false;
            }

            const std::vector<uint8_t>& image = images.emplace_back(makeImage(picture));
            const BYTE side = static_cast<BYTE>(picture.side % k_largestSide);

            append(directory, side);
            append(directory, side);
            append(directory, WORD{0});
            append(directory, WORD{1});
            append(directory, k_bitsPerPixel);
            append(directory, static_cast<DWORD>(image.size()));
            append(directory, static_cast<WORD>(images.size()));
        }

        DWORD error = ERROR_SUCCESS;

        for(int attempt = 0; attempt < k_attemptsWhileVirusScannerReads; ++attempt)
        {
            error = writeIcon(program, images, directory);

            if(error == ERROR_SUCCESS)
            {
                SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, program.c_str(), nullptr);
                return true;
            }

            if(error == ERROR_BAD_EXE_FORMAT || error == ERROR_FILE_NOT_FOUND)
                break;

            std::this_thread::sleep_for(k_pause);
        }

        VLX_ERROR("Failed to write the icon of {}, error {}", core::toUtf8(program), error);
        return false;
    }
} //namespace vlx::platform
