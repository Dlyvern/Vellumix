#include "pack/pack_far_cell.hpp"

#include "assets/binary_file.hpp"

namespace vlx::engine
{
    std::vector<std::byte> PackFarCell::write(std::span<const PackFarCell> cells)
    {
        std::vector<std::byte> bytes;
        assets::BinaryWriter writer(bytes);
        writer.writeArray(cells);
        writer.finish();
        return bytes;
    }

    std::vector<PackFarCell> PackFarCell::read(std::span<const std::byte> bytes)
    {
        assets::BinaryReader reader(bytes);
        std::vector<PackFarCell> cells = reader.readArray<PackFarCell>();
        return reader.finish() ? cells : std::vector<PackFarCell>();
    }
} //namespace vlx::engine
