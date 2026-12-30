#include "shader/shader_compiler.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <SPIRV/GlslangToSpv.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <unordered_set>
#include <utility>

namespace vlx::editor
{
    static constexpr std::string_view k_materialFile = "custom_material.glsl";
    static constexpr const char* k_preamble = "#extension GL_GOOGLE_include_directive : require\n#extension GL_EXT_buffer_reference_uvec2 : require\n#define VLX_CUSTOM_MATERIAL\n";

    class ShaderCompiler::Includer final : public glslang::TShader::Includer
    {
    public:
        Includer(const ShaderCompiler& compiler, std::string_view material) : m_compiler(compiler), m_material(material)
        {

        }

        IncludeResult* includeLocal(const char* name, const char* includer, size_t depth) override
        {
            std::optional<std::string> text = name == k_materialFile ? std::optional(std::string(m_material)) : m_compiler.readSource(name);

            if(!text)
                return nullptr;

            const std::string& kept = *m_texts.emplace_back(std::make_unique<std::string>(*std::move(text)));
            return m_results.emplace_back(std::make_unique<IncludeResult>(name, kept.data(), kept.size(), nullptr)).get();
        }

        void releaseInclude(IncludeResult* result) override
        {

        }

    private:
        const ShaderCompiler& m_compiler;
        std::string_view m_material;
        std::vector<std::unique_ptr<std::string>> m_texts;
        std::vector<std::unique_ptr<IncludeResult>> m_results;
    };

    ShaderCompiler::ShaderCompiler(std::filesystem::path sources) : m_sources(std::move(sources))
    {
        glslang::InitializeProcess();
    }

    ShaderCompiler::~ShaderCompiler()
    {
        glslang::FinalizeProcess();
    }

    CompiledShader ShaderCompiler::load(const engine::assets::ShaderCache& cache, std::string_view setup, std::string_view shader, std::string_view material) const
    {
        const uint64_t content = readContent(shader, material);

        if(std::optional<std::vector<uint32_t>> saved = cache.load(setup, shader, content))
            return {.code = *std::move(saved), .cached = true};

        CompiledShader compiled = compile(shader, material);

        if(!compiled.code.empty())
            cache.save(setup, shader, content, compiled.code);

        return compiled;
    }

    CompiledShader ShaderCompiler::compile(std::string_view shader, std::string_view material) const
    {
        constexpr int k_vulkanDialect = 100;
        constexpr int k_defaultVersion = 460;
        constexpr auto k_messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);

        CompiledShader compiled;
        const std::optional<std::string> text = readSource(shader);

        if(!text)
        {
            compiled.error = std::format("The file {} is missing in {}", shader, core::toUtf8(m_sources));
            compiled.log = compiled.error;
            return compiled;
        }

        const std::string name(shader);
        const char* texts[] = {text->c_str()};
        const char* names[] = {name.c_str()};
        const int lengths[] = {static_cast<int>(text->size())};

        glslang::TShader fragment(EShLangFragment);
        fragment.setStringsWithLengthsAndNames(texts, lengths, names, 1);
        fragment.setPreamble(k_preamble);
        fragment.setEnvInput(glslang::EShSourceGlsl, EShLangFragment, glslang::EShClientVulkan, k_vulkanDialect);
        fragment.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3);
        fragment.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_6);

        Includer includer(*this, material);

        if(!fragment.parse(GetDefaultResources(), k_defaultVersion, ENoProfile, false, false, k_messages, includer))
        {
            findError(fragment.getInfoLog(), compiled);
            return compiled;
        }

        glslang::TProgram program;
        program.addShader(&fragment);

        if(!program.link(k_messages))
        {
            findError(program.getInfoLog(), compiled);
            return compiled;
        }

        spv::SpvBuildLogger logger;
        glslang::GlslangToSpv(*program.getIntermediate(EShLangFragment), compiled.code, &logger);

        if(compiled.code.empty())
            findError(logger.getAllMessages(), compiled);

        return compiled;
    }

    uint64_t ShaderCompiler::readContent(std::string_view shader, std::string_view material) const
    {
        constexpr std::string_view k_include = "#include \"";

        using engine::assets::ShaderCache;

        uint64_t content = ShaderCache::addToContent(static_cast<uint64_t>(glslang::GetSpirvGeneratorVersion()), k_preamble);
        content = ShaderCache::addToContent(content, material);

        std::unordered_set<std::string> known{std::string(shader), std::string(k_materialFile)};
        std::vector<std::string> open{std::string(shader)};

        while(!open.empty())
        {
            const std::string text = readSource(open.back()).value_or(std::string());
            open.pop_back();
            content = ShaderCache::addToContent(content, text);

            for(size_t start = text.find(k_include); start != std::string::npos; start = text.find(k_include, start))
            {
                start += k_include.size();
                std::string name = text.substr(start, text.find('"', start) - start);

                if(known.insert(name).second)
                    open.push_back(std::move(name));
            }
        }

        return content;
    }

    std::optional<std::string> ShaderCompiler::readSource(std::string_view name) const
    {
        std::ifstream file(m_sources / name, std::ios::binary);

        if(!file)
            return std::nullopt;

        return std::string(std::istreambuf_iterator<char>(file), {});
    }

    void ShaderCompiler::findError(const std::string& log, CompiledShader& out)
    {
        constexpr std::string_view k_error = "ERROR: ";

        const size_t start = log.find(k_error);
        std::string_view line = std::string_view(log).substr(start == std::string::npos ? 0 : start + k_error.size());
        line = line.substr(0, line.find('\n'));

        out.log = log;
        out.error = core::trim(line);

        if(!line.starts_with(k_materialFile) || line.size() <= k_materialFile.size())
            return;

        line.remove_prefix(k_materialFile.size() + 1);

        uint32_t number = 0;
        const auto [last, error] = std::from_chars(line.data(), line.data() + line.size(), number);

        if(error != std::errc{})
            return;

        out.materialLine = number;
        line.remove_prefix(std::min<size_t>(static_cast<size_t>(last - line.data()) + 1, line.size()));
        out.error = core::trim(line);
    }
} //namespace vlx::editor
