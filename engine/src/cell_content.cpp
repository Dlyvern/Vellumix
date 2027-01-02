#include "cell_content.hpp"

#include "scene_cells.hpp"
#include "scene_folder.hpp"
#include "scene_objects.hpp"

#include "vellumix/core/log.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <string_view>

namespace vlx::engine
{
    std::unique_ptr<CellContent> CellContent::read(std::span<const std::byte> bytes, const std::string& name)
    {
        try
        {
            const nlohmann::json json = SceneFolder::parseCell({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, name);
            const ArrangedScene arranged = SceneCells::arrange(json);
            const std::vector<bool> isSplit = SceneCells::findSplit(arranged);

            auto content = std::make_unique<CellContent>();
            std::vector<Primitive> primitives(arranged.objects.size(), Primitive::None);

            const std::vector<Entity> entities = addObjects(arranged, content->scene, [&](Primitive primitive)
            {
                primitives[content->scene.getEntityCount() - 1] = primitive;
                return MeshId{};
            });

            content->objects.reserve(entities.size());

            for(size_t i = 0; i < entities.size(); ++i)
            {
                const ArrangedObject& object = arranged.objects[i];
                const bool isTop = !object.parent || isSplit[*object.parent];

                CellObject& added = content->objects.emplace_back();
                added.source = entities[i];
                added.primitive = primitives[i];
                added.isTop = isTop;
                added.isGroup = isSplit[i];

                if(isTop)
                    added.group = object.parentId;
                else
                    added.parent = object.parent;
            }

            return content;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read {}: {}", name, error.what());
            return nullptr;
        }
    }
} //namespace vlx::engine
