#include "assets/dds_loader.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    struct DdsPixelFormat
    {
        uint32_t size;
        uint32_t flags;
        uint32_t fourCC;
        uint32_t rgbBitCount;
        uint32_t rMask;
        uint32_t gMask;
        uint32_t bMask;
        uint32_t aMask;
    };

    struct DdsHeader
    {
        uint32_t size;
        uint32_t flags;
        uint32_t height;
        uint32_t width;
        uint32_t pitchOrLinearSize;
        uint32_t depth;
        uint32_t mipMapCount;
        uint32_t reserved1[11];
        DdsPixelFormat pixelFormat;
        uint32_t caps;
        uint32_t caps2;
        uint32_t caps3;
        uint32_t caps4;
        uint32_t reserved2;
    };

    struct DdsHeaderDx10
    {
        uint32_t dxgiFormat;
        uint32_t resourceDimension;
        uint32_t miscFlag;
        uint32_t arraySize;
        uint32_t miscFlags2;
    };

    static_assert(sizeof(DdsPixelFormat) == 32);
    static_assert(sizeof(DdsHeader) == 124);
    static_assert(sizeof(DdsHeaderDx10) == 20);

    constexpr uint32_t makeFourCC(char a, char b, char c, char d)
    {
        return static_cast<uint32_t>(static_cast<uint8_t>(a))
             | static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8
             | static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16
             | static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24;
    }

    constexpr uint32_t k_magic = makeFourCC('D', 'D', 'S', ' ');
    constexpr uint32_t k_fourCCDxt1 = makeFourCC('D', 'X', 'T', '1');
    constexpr uint32_t k_fourCCDxt5 = makeFourCC('D', 'X', 'T', '5');
    constexpr uint32_t k_fourCCAti2 = makeFourCC('A', 'T', 'I', '2');
    constexpr uint32_t k_fourCCBc5u = makeFourCC('B', 'C', '5', 'U');
    constexpr uint32_t k_fourCCDx10 = makeFourCC('D', 'X', '1', '0');

    constexpr uint32_t k_pixelFormatFourCC = 0x4;
    constexpr uint32_t k_caps2Cubemap = 0x200;
    constexpr uint32_t k_caps2Volume = 0x200000;

    constexpr uint32_t k_dxgiBc1Unorm = 71;
    constexpr uint32_t k_dxgiBc1Srgb = 72;
    constexpr uint32_t k_dxgiBc3Unorm = 77;
    constexpr uint32_t k_dxgiBc3Srgb = 78;
    constexpr uint32_t k_dxgiBc5Unorm = 83;
    constexpr uint32_t k_dxgiBc7Unorm = 98;
    constexpr uint32_t k_dxgiBc7Srgb = 99;

    using vlx::gpu::Format;

    Format formatFromFourCC(uint32_t fourCC)
    {
        switch(fourCC)
        {
            case k_fourCCDxt1: return Format::BC1Unorm;
            case k_fourCCDxt5: return Format::BC3Unorm;
            case k_fourCCAti2:
            case k_fourCCBc5u: return Format::BC5Unorm;
            default: return Format::Undefined;
        }
    }

    Format formatFromDxgi(uint32_t dxgi)
    {
        switch(dxgi)
        {
            case k_dxgiBc1Unorm: return Format::BC1Unorm;
            case k_dxgiBc1Srgb: return Format::BC1Srgb;
            case k_dxgiBc3Unorm: return Format::BC3Unorm;
            case k_dxgiBc3Srgb: return Format::BC3Srgb;
            case k_dxgiBc5Unorm: return Format::BC5Unorm;
            case k_dxgiBc7Unorm: return Format::BC7Unorm;
            case k_dxgiBc7Srgb: return Format::BC7Srgb;
            default: return Format::Undefined;
        }
    }

    uint32_t blockBytes(Format format)
    {
        switch(format)
        {
            case Format::BC1Unorm:
            case Format::BC1Srgb: return 8;
            case Format::BC3Unorm:
            case Format::BC3Srgb:
            case Format::BC5Unorm:
            case Format::BC7Unorm:
            case Format::BC7Srgb: return 16;
            default: return 0;
        }
    }

    std::string fourCCText(uint32_t fourCC)
    {
        std::string text(4, ' ');
        for(int i = 0; i < 4; ++i)
        {
            const char c = static_cast<char>((fourCC >> (8 * i)) & 0xFF);
            text[i] = (c >= 32 && c < 127) ? c : '?';
        }
        return text;
    }

    bool readFile(const std::filesystem::path& path, std::vector<std::byte>& out)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if(!file)
        {
            return false;
        }

        const std::streamsize size = file.tellg();
        if(size < 0)
        {
            return false;
        }

        out.resize(static_cast<size_t>(size));
        file.seekg(0);
        return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()), size));
    }
}

namespace vlx::engine::assets
{
    bool loadDds(const std::filesystem::path& path, TextureData& out)
    {
        const std::string name = path.filename().string();

        std::vector<std::byte> file;
        if(!readFile(path, file))
        {
            VLX_ERROR("DDS {}: cannot read file", name);
            return false;
        }

        if(file.size() < sizeof(uint32_t) + sizeof(DdsHeader))
        {
            VLX_ERROR("DDS {}: file too small", name);
            return false;
        }

        uint32_t magic = 0;
        std::memcpy(&magic, file.data(), sizeof(magic));
        if(magic != k_magic)
        {
            VLX_ERROR("DDS {}: bad magic", name);
            return false;
        }

        DdsHeader header{};
        std::memcpy(&header, file.data() + sizeof(magic), sizeof(header));
        if(header.size != sizeof(DdsHeader) || header.pixelFormat.size != sizeof(DdsPixelFormat))
        {
            VLX_ERROR("DDS {}: bad header size", name);
            return false;
        }

        if((header.caps2 & (k_caps2Cubemap | k_caps2Volume)) != 0)
        {
            VLX_ERROR("DDS {}: cubemaps and volume textures are not supported", name);
            return false;
        }

        if((header.pixelFormat.flags & k_pixelFormatFourCC) == 0)
        {
            VLX_ERROR("DDS {}: uncompressed DDS is not supported", name);
            return false;
        }

        size_t dataOffset = sizeof(magic) + sizeof(DdsHeader);
        Format format = Format::Undefined;

        if(header.pixelFormat.fourCC == k_fourCCDx10)
        {
            if(file.size() < dataOffset + sizeof(DdsHeaderDx10))
            {
                VLX_ERROR("DDS {}: file too small for DX10 header", name);
                return false;
            }

            DdsHeaderDx10 dx10{};
            std::memcpy(&dx10, file.data() + dataOffset, sizeof(dx10));
            dataOffset += sizeof(DdsHeaderDx10);

            if(dx10.arraySize > 1)
            {
                VLX_ERROR("DDS {}: texture arrays are not supported", name);
                return false;
            }

            format = formatFromDxgi(dx10.dxgiFormat);
            if(format == Format::Undefined)
            {
                VLX_ERROR("DDS {}: unsupported DXGI format {}", name, dx10.dxgiFormat);
                return false;
            }
        }
        else
        {
            format = formatFromFourCC(header.pixelFormat.fourCC);
            if(format == Format::Undefined)
            {
                VLX_ERROR("DDS {}: unsupported FourCC '{}'", name, fourCCText(header.pixelFormat.fourCC));
                return false;
            }
        }

        if(header.width == 0 || header.height == 0)
        {
            VLX_ERROR("DDS {}: zero size", name);
            return false;
        }

        const uint32_t mipCount = std::max(1u, header.mipMapCount);
        const uint32_t bytesPerBlock = blockBytes(format);

        std::vector<MipLevel> mipmaps;
        mipmaps.reserve(mipCount);

        uint32_t width = header.width;
        uint32_t height = header.height;
        uint64_t offset = 0;

        for(uint32_t level = 0; level < mipCount; ++level)
        {
            const uint64_t blocksX = std::max(1u, (width + 3) / 4);
            const uint64_t blocksY = std::max(1u, (height + 3) / 4);

            MipLevel& mip = mipmaps.emplace_back();
            mip.width = width;
            mip.height = height;
            mip.offset = offset;
            mip.size = blocksX * blocksY * bytesPerBlock;

            offset += mip.size;
            width = std::max(1u, width / 2);
            height = std::max(1u, height / 2);
        }

        if(dataOffset + offset > file.size())
        {
            VLX_ERROR("DDS {}: truncated, need {} bytes, have {}", name, dataOffset + offset, file.size());
            return false;
        }

        out.format = format;
        out.width = header.width;
        out.height = header.height;
        out.depth = 1;
        out.mipmaps = std::move(mipmaps);
        out.bytes.assign(file.begin() + static_cast<std::ptrdiff_t>(dataOffset), file.begin() + static_cast<std::ptrdiff_t>(dataOffset + offset));
        return true;
    }
} //namespace vlx::engine::assets
