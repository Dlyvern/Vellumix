#include "material_slots.hpp"

#include "icons.hpp"
#include "material_picker.hpp"

#include "engine/components/own_materials.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/button.hpp"

#include <unordered_set>

namespace vlx::editor
{
    using engine::components::OwnMaterials;
    using engine::components::StaticMesh;

    MaterialSlots::MaterialSlots(SceneSelection& selection, const engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, AssetPictures& pictures) : m_selection(selection), m_assets(assets), m_models(models), m_database(database), m_pictures(pictures), m_entity(selection.getEntity())
    {
        setLayout({ui::Direction::Column});
    }

    void MaterialSlots::update()
    {
        const StaticMesh* staticMesh = getEntity().get<StaticMesh>();
        const engine::MeshId mesh = staticMesh ? staticMesh->mesh : engine::MeshId{};

        if(mesh != m_mesh)
            showMesh(mesh);

        if(m_list)
            m_list->update();
    }

    bool MaterialSlots::isEmpty() const
    {
        return m_list == nullptr;
    }

    void MaterialSlots::showMesh(engine::MeshId id)
    {
        constexpr float k_nameWidth = 104.0f;

        if(m_list)
            m_list->deleteLater();

        m_mesh = id;
        m_list = nullptr;

        const engine::Mesh* mesh = m_assets.get(id);

        if(!mesh)
            return;

        std::unordered_set<std::string> names;
        m_list = &add<PropertyList>(k_nameWidth);

        for(const engine::MeshSection& section : mesh->sections)
        {
            const engine::Material* material = m_assets.get(section.material);

            if(material && names.insert(material->name).second)
                addRow(section.material, material->name, mesh->primitive != engine::Primitive::None);
        }
    }

    void MaterialSlots::addRow(engine::MaterialId modelMaterial, const std::string& name, bool isPrimitive)
    {
        constexpr float k_buttonSize = 28.0f;

        PropertyRow& row = m_list->addRow(isPrimitive ? "Material" : name);
        row.shortenName();
        row.describe(isPrimitive ? "" : "This part of the model is called " + name);

        ui::Widget& content = row.getContent();

        auto& choice = content.add<ui::Button>("");
        choice.setStretch(1.0f);

        auto& picker = choice.add<MaterialPicker>(m_database, m_pictures);
        picker.onPicked = [this, modelMaterial, name](const std::filesystem::path& file) { choose(modelMaterial, name, file); };

        choice.onClicked = [this, modelMaterial, name, &picker]
        {
            picker.setFile(findFile(modelMaterial, name));
            picker.openBelow();
        };

        auto& open = content.add<ui::Button>("");
        open.setIcon(icons::drawMaterial);
        open.setSize({k_buttonSize, 0.0f});
        open.onClicked = [this, modelMaterial, name]
        {
            if(const std::optional<std::filesystem::path> file = findFile(modelMaterial, name); file && onOpened)
                onOpened(*file);
        };

        auto& back = content.add<ui::Button>("");
        back.setIcon(icons::drawReset);
        back.setSize({k_buttonSize, 0.0f});
        back.setTooltip(isPrimitive ? "Back to the default material" : "Back to the material of the model");
        back.onClicked = [this, name] { reset(name); };

        row.onUpdate = [this, modelMaterial, name, isPrimitive, &choice, &picker, &open, &back]
        {
            const bool hasFile = findFile(modelMaterial, name).has_value();
            picker.update();

            choice.setText(getText(modelMaterial, name, isPrimitive));
            choice.setTooltip(choice.getText() + "\nClick to use another material for this object only");
            open.setEnabled(hasFile);
            open.setTooltip(hasFile ? "Open in the material editor.\nA change there counts for every object with this material." : "This material has no file that can be opened");
            back.setVisible(findChoice(name) != nullptr);
        };
    }

    engine::Entity MaterialSlots::getEntity() const
    {
        return m_entity == m_selection.getEntity() ? m_entity : engine::Entity{};
    }

    const engine::assets::AssetReference* MaterialSlots::findChoice(const std::string& name) const
    {
        const OwnMaterials* materials = getEntity().get<OwnMaterials>();
        return materials ? materials->find(name) : nullptr;
    }

    std::optional<std::filesystem::path> MaterialSlots::findFile(engine::MaterialId modelMaterial, const std::string& name) const
    {
        const engine::assets::AssetReference* choice = findChoice(name);
        return choice ? m_database.findPath(*choice) : findModelFile(modelMaterial);
    }

    std::optional<std::filesystem::path> MaterialSlots::findModelFile(engine::MaterialId modelMaterial) const
    {
        const engine::Material* material = m_assets.get(modelMaterial);
        return material ? m_database.findPath(material->source) : std::nullopt;
    }

    std::string MaterialSlots::getText(engine::MaterialId modelMaterial, const std::string& name, bool isPrimitive) const
    {
        if(const std::optional<std::filesystem::path> file = findFile(modelMaterial, name))
            return core::toUtf8(file->stem());

        if(const engine::assets::AssetReference* choice = findChoice(name))
            return "Missing: " + core::toUtf8(core::fromUtf8(choice->lastPath).stem());

        return isPrimitive ? "Default" : "From the model";
    }

    void MaterialSlots::choose(engine::MaterialId modelMaterial, const std::string& name, const std::filesystem::path& file)
    {
        if(findModelFile(modelMaterial) == file)
        {
            reset(name);
            return;
        }

        engine::Entity entity = getEntity();

        if(!entity.isValid())
            return;

        const engine::assets::AssetReference reference = m_database.makeReference(file);

        if(!m_assets.findMaterial(reference.asset).valid())
            m_models.loadInBackground(file);

        OwnMaterials* materials = entity.get<OwnMaterials>();
        (materials ? *materials : entity.add<OwnMaterials>()).set(name, reference);
    }

    void MaterialSlots::reset(const std::string& name)
    {
        engine::Entity entity = getEntity();
        OwnMaterials* materials = entity.get<OwnMaterials>();

        if(!materials)
            return;

        materials->reset(name);

        if(materials->isEmpty())
            entity.remove<OwnMaterials>();
    }
} //namespace vlx::editor
