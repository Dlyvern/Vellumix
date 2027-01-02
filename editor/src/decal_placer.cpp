#include "decal_placer.hpp"

#include "asset_folders.hpp"
#include "decal_placement.hpp"

#include "engine/assets/texture_data.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/name.hpp"

#include "vellumix/core/path.hpp"

#include <utility>

namespace vlx::editor
{
    DecalPlacer::DecalPlacer(SceneSelection& selection, const engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database) : m_selection(selection), m_assets(assets), m_models(models), m_database(database)
    {

    }

    void DecalPlacer::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    bool DecalPlacer::aim(const ui::DragData& data, math::Vec2 place)
    {
        if(m_dropped || !hold(data))
            return false;

        if(place != m_aimedPlace)
        {
            m_aimedPlace = place;
            m_request = place;
        }

        return true;
    }

    void DecalPlacer::drop(const ui::DragData& data, math::Vec2 place)
    {
        if(m_dropped || !hold(data))
            return;

        m_dropped = Dropped{place, m_selection.getSceneSwitchCount()};
        m_request = place;
    }

    void DecalPlacer::cancel()
    {
        if(m_dropped)
            return;

        m_decal.reset();
        m_aimedPlace.reset();
        m_request.reset();
        m_shown.reset();
    }

    std::optional<math::Vec2> DecalPlacer::takeRequest()
    {
        return std::exchange(m_request, std::nullopt);
    }

    void DecalPlacer::finish(const SurfacePicker::Result& result)
    {
        if(!m_decal || !m_camera || (m_dropped && result.place != m_dropped->place))
            return;

        m_shown.reset();

        if(result.surface)
            m_shown = DecalPlacement::find(*result.surface, m_camera->getRight());

        if(!m_dropped)
            return;

        const bool isSameScene = m_dropped->sceneSwitchCount == m_selection.getSceneSwitchCount();

        if(m_shown && isSameScene)
            create(*m_shown);

        m_dropped.reset();
        cancel();
    }

    std::optional<math::Mat4> DecalPlacer::getBox() const
    {
        if(!m_decal || !m_shown)
            return std::nullopt;

        return math::scale(m_shown->matrix(), m_decal->size);
    }

    bool DecalPlacer::hold(const ui::DragData& data)
    {
        const auto* item = data.get<AssetFolders::Item>();

        if(!item || item->type != AssetFolders::ItemType::Material)
            return false;

        if(m_decal && m_decal->material == item->path)
            return m_decal->isDecal;

        m_decal = Decal{.material = item->path};
        engine::assets::MaterialFile material;

        if(engine::assets::loadMaterial(m_database.getMaterialPath(item->path), material) && material.surface == engine::assets::AlphaMode::Decal)
        {
            m_decal->isDecal = true;
            m_decal->size = findSize(material);
        }

        return m_decal->isDecal;
    }

    std::vector<engine::assets::AssetReference> DecalPlacer::findPictures(const engine::assets::MaterialFile& material)
    {
        if(!material.shader)
            return material.getTextures();

        std::vector<engine::assets::AssetReference> pictures;

        for(const engine::assets::ShaderNode& node : material.shader->getNodes())
        {
            if(node.texture)
                pictures.push_back(*node.texture);
        }

        return pictures;
    }

    math::Vec3 DecalPlacer::findSize(const engine::assets::MaterialFile& material) const
    {
        for(const engine::assets::AssetReference& reference : findPictures(material))
        {
            const std::optional<std::filesystem::path> file = m_database.findPath(reference);
            engine::assets::TextureData layout;

            if(file && engine::assets::loadTextureLayout(*file, layout))
                return DecalPlacement::findSize(math::Vec2(layout.width, layout.height) * material.repeat);
        }

        return DecalPlacement::findSize({});
    }

    void DecalPlacer::create(const engine::components::Transform& transform)
    {
        engine::Scene* scene = m_selection.getScene();

        if(!scene)
            return;

        const engine::assets::AssetReference material = m_database.makeReference(m_decal->material);

        engine::Entity entity = scene->createEntity();
        entity.transform() = transform;
        entity.add<engine::components::Name>(engine::components::Name{core::toUtf8(m_decal->material.stem())});
        entity.add<engine::components::Decal>(engine::components::Decal{.material = material, .size = m_decal->size});

        if(!m_assets.findMaterial(material.asset).valid())
            m_models.loadInBackground(m_decal->material);

        m_selection.select(entity);
    }
} //namespace vlx::editor
