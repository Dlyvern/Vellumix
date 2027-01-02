#include "pack/pack_program.hpp"

#include "assets/binary_file.hpp"

#include <cstdint>
#include <utility>

namespace vlx::engine
{
    static constexpr uint32_t k_formatVersion = 3;

    std::vector<std::byte> writePackProgram(const SceneProgram& program)
    {
        const auto& [setup, valueCount, hasSubsurface, hasRoughness, movesHoles, lit, surface, surfaceWithSubsurface, probeLook, cutOut, cutOutMotion, cutOutMask, translucent, translucentAsSolid, translucentMotion, backgroundScatter, decal] = program;

        std::vector<std::byte> bytes;
        assets::BinaryWriter writer(bytes);

        writer.write(k_formatVersion);
        writer.writeText(setup);
        writer.write(static_cast<uint64_t>(valueCount));
        writer.write(static_cast<uint8_t>(hasSubsurface));
        writer.write(static_cast<uint8_t>(hasRoughness));
        writer.write(static_cast<uint8_t>(movesHoles));

        for(const gpu::Shader& shader : {lit, surface, surfaceWithSubsurface, probeLook, cutOut, cutOutMotion, translucent, translucentAsSolid, translucentMotion, backgroundScatter, decal})
            writer.writeArray(shader.getCode());

        writer.finish();
        return bytes;
    }

    std::optional<SceneProgram> readPackProgram(std::span<const std::byte> bytes)
    {
        assets::BinaryReader reader(bytes);

        if(reader.read<uint32_t>() != k_formatVersion)
            return std::nullopt;

        SceneProgram program;
        program.setup = reader.readText();
        program.valueCount = static_cast<size_t>(reader.read<uint64_t>());
        program.hasSubsurface = reader.read<uint8_t>() != 0;
        program.hasRoughness = reader.read<uint8_t>() != 0;
        program.movesHoles = reader.read<uint8_t>() != 0;

        for(gpu::Shader* shader : {&program.lit, &program.surface, &program.surfaceWithSubsurface, &program.probeLook, &program.cutOut, &program.cutOutMotion, &program.translucent, &program.translucentAsSolid, &program.translucentMotion, &program.backgroundScatter, &program.decal})
            *shader = gpu::Shader(reader.readArray<uint32_t>());

        return reader.finish() ? std::optional(std::move(program)) : std::nullopt;
    }
} //namespace vlx::engine
