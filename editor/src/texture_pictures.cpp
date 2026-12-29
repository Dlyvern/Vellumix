#include "texture_pictures.hpp"

#include "material_graph.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/node_view.hpp"

#include <chrono>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    TexturePictures::TexturePictures(core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database, float scale) : m_threadPool(threadPool), m_database(database)
    {
        m_smallSide = static_cast<uint32_t>(std::ceil(ui::NodePicture::k_size * scale));
        m_largeSide = static_cast<uint32_t>(std::ceil(k_largeSize * scale));
    }

    void TexturePictures::clear()
    {
        m_pictures.clear();
        m_loading.clear();
    }

    void TexturePictures::request(const engine::assets::MaterialFile& material)
    {
        for(const MaterialNode node : k_textureNodes)
        {
            const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(material, node);
            const std::optional<std::filesystem::path> file = texture ? m_database.findPath(*texture) : std::nullopt;

            if(!file || m_pictures.contains(*file) || m_loading.contains(*file))
                continue;

            m_loading.emplace(*file, m_threadPool.submit([file = *file, smallSide = m_smallSide, largeSide = m_largeSide]
            {
                return load(file, smallSide, largeSide);
            }));
        }
    }

    bool TexturePictures::update()
    {
        const auto makeBitmap = [](engine::assets::TexturePicture& picture) -> std::shared_ptr<const ui::Bitmap>
        {
            return picture.pixels.empty() ? nullptr : ui::Bitmap::create(picture.width, picture.height, std::move(picture.pixels));
        };

        const size_t arrived = std::erase_if(m_loading, [&](auto& entry)
        {
            if(entry.second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;

            Loaded loaded = entry.second.get();
            m_pictures[entry.first] = {makeBitmap(loaded.small), makeBitmap(loaded.large), loaded.large.sourceWidth, loaded.large.sourceHeight};
            return true;
        });

        return arrived > 0;
    }

    const TexturePictures::Picture* TexturePictures::find(const engine::assets::AssetReference& texture) const
    {
        const std::optional<std::filesystem::path> file = m_database.findPath(texture);
        const auto found = file ? m_pictures.find(*file) : m_pictures.end();
        return found == m_pictures.end() ? nullptr : &found->second;
    }

    std::string TexturePictures::describe(const engine::assets::AssetReference& texture) const
    {
        const std::optional<std::filesystem::path> file = m_database.findPath(texture);
        const std::string name = core::toUtf8(file ? file->filename() : core::fromUtf8(texture.lastPath).filename());
        return std::format("{}\n{}", name, getSizeText(texture));
    }

    std::string TexturePictures::getSizeText(const engine::assets::AssetReference& texture) const
    {
        if(!m_database.findPath(texture))
            return "This file is missing";

        const Picture* picture = find(texture);

        if(!picture)
            return "Loading...";

        return picture->small ? std::format("{} x {}", picture->width, picture->height) : "This file could not be read";
    }

    TexturePictures::Loaded TexturePictures::load(const std::filesystem::path& file, uint32_t smallSide, uint32_t largeSide)
    {
        Loaded loaded;

        if(engine::assets::loadTexturePicture(file, largeSide, loaded.large))
            loaded.small = engine::assets::shrinkPicture(loaded.large, smallSide);

        return loaded;
    }
} //namespace vlx::editor
