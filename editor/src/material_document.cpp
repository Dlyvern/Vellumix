#include "material_document.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <format>
#include <memory>
#include <optional>

namespace vlx::editor
{
    using engine::assets::MaterialFile;
    using engine::assets::MaterialPath;
    using engine::assets::ShaderNode;

    class MaterialDocument::StateChange final : public history::Change
    {
    public:
        StateChange(MaterialDocument& document, const State& before, const State& after) : m_document(document), m_before(before), m_after(after)
        {

        }

        void undo() override
        {
            m_document.apply(m_before);
        }

        void redo() override
        {
            m_document.apply(m_after);
        }

        bool absorb(const history::Change& newer) override
        {
            const auto* other = dynamic_cast<const StateChange*>(&newer);

            if(!other)
                return false;

            m_after = other->m_after;
            return true;
        }

    private:
        MaterialDocument& m_document;
        State m_before;
        State m_after;
    };

    bool MaterialDocument::open(const MaterialPath& path)
    {
        MaterialFile material;
        m_open = engine::assets::loadMaterial(path, material);
        m_path = path.file;
        m_saved = material;
        m_glow = {};
        m_history.clear();
        readParent(path.parent);
        apply({material, MaterialGraph::needsColorNode(material)});
        return m_open;
    }

    bool MaterialDocument::refresh(const MaterialPath& path)
    {
        if(isChild())
        {
            readParent(path.parent);
            m_saved = followParent(m_saved);
            apply(m_state);
        }

        MaterialFile material;

        if(hasChanges() || (engine::assets::loadMaterial(path, material) == m_open && material == m_saved))
            return false;

        open(path);
        return true;
    }

    bool MaterialDocument::save()
    {
        if(!m_open || !engine::assets::saveMaterial(m_path, m_state.material))
            return false;

        m_saved = m_state.material;
        ++m_revision;
        return true;
    }

    void MaterialDocument::changeValue(uint32_t box, const engine::assets::ShaderValue& value)
    {
        const ShaderNode* node = findBox(box);

        if(!node || !isChild() || !node->accepts(value))
            return;

        MaterialFile material = m_state.material;
        material.parent->change(*node, value);
        change(std::format("Change {}", node->name), material);
    }

    void MaterialDocument::resetValue(uint32_t box)
    {
        const ShaderNode* node = findBox(box);

        if(!node || !isChild())
            return;

        MaterialFile material = m_state.material;
        material.parent->reset(node->name);
        change(std::format("Reset {}", node->name), material);
    }

    void MaterialDocument::change(std::string_view label, const MaterialFile& material)
    {
        if(followParent(material) != m_state.material)
            setState({material, m_state.colorNode || MaterialGraph::needsColorNode(material)}, label);
    }

    void MaterialDocument::setGlow(const Glow& glow)
    {
        m_glow = glow;

        MaterialFile material = m_state.material;
        material.glow = glow.color * glow.strength;
        change("Change Glow", material);
    }

    void MaterialDocument::addColorNode()
    {
        if(!hasColorNode())
            setState({m_state.material, true}, "Add Color");
    }

    void MaterialDocument::setTexture(MaterialNode node, const engine::assets::AssetReference& texture)
    {
        const MaterialGraph::TextureMember member = MaterialGraph::findTextureMember(node);

        if(!member || m_state.material.*member == texture)
            return;

        State state = m_state;
        state.material.*member = texture;

        if(m_state.material.*member)
        {
            setState(state, "Change Texture");
            return;
        }

        adaptValues(state, node);
        setState(state, "Add Texture");
    }

    void MaterialDocument::remove(MaterialNode node)
    {
        if(!canRemove(node))
            return;

        State state = m_state;

        if(node == MaterialNode::Color)
        {
            state.colorNode = false;
            state.material.color = math::Vec4(math::Vec3(1.0f), state.material.color.a);
            setState(state, "Remove Color");
            return;
        }

        (state.material.*MaterialGraph::findTextureMember(node)).reset();
        adaptValues(state, node);
        setState(state, "Remove Texture");
    }

    void MaterialDocument::endFrame(bool interacting)
    {
        m_history.endFrame(interacting);
    }

    const std::filesystem::path& MaterialDocument::getPath() const
    {
        return m_path;
    }

    std::string MaterialDocument::getName() const
    {
        return core::toUtf8(m_path.stem());
    }

    const MaterialFile& MaterialDocument::getMaterial() const
    {
        return m_state.material;
    }

    const MaterialFile& MaterialDocument::getSaved() const
    {
        return m_saved;
    }

    const MaterialDocument::Glow& MaterialDocument::getGlow() const
    {
        return m_glow;
    }

    MaterialGraph MaterialDocument::getGraph() const
    {
        return MaterialGraph::make(m_state.material, m_state.colorNode);
    }

    history::History& MaterialDocument::getHistory()
    {
        return m_history;
    }

    uint64_t MaterialDocument::getRevision() const
    {
        return m_revision;
    }

    bool MaterialDocument::isOpen() const
    {
        return m_open;
    }

    bool MaterialDocument::isChild() const
    {
        return m_state.material.parent.has_value();
    }

    bool MaterialDocument::isChanged(uint32_t box) const
    {
        const ShaderNode* node = findBox(box);
        return node && isChild() && m_state.material.parent->isChanged(*node);
    }

    bool MaterialDocument::hasChanges() const
    {
        return m_state.material != m_saved;
    }

    bool MaterialDocument::hasColorNode() const
    {
        return m_state.colorNode;
    }

    bool MaterialDocument::canRemove(MaterialNode node) const
    {
        if(node == MaterialNode::Color)
            return m_state.colorNode && m_state.material.baseColorTexture;

        return MaterialGraph::findTexture(m_state.material, node).has_value();
    }

    void MaterialDocument::adaptValues(State& state, MaterialNode changedTexture)
    {
        struct Share
        {
            MaterialNode texture{MaterialNode::Surface};
            float MaterialFile::* value{nullptr};
        };

        constexpr std::array<Share, 3> k_shares
        {{
            {MaterialNode::OcclusionTexture, &MaterialFile::occlusion},
            {MaterialNode::RoughnessTexture, &MaterialFile::roughness},
            {MaterialNode::MetallicTexture, &MaterialFile::metallic}
        }};

        MaterialFile& material = state.material;

        if(changedTexture == MaterialNode::BaseColorTexture)
            state.colorNode = MaterialGraph::needsColorNode(material);

        if(changedTexture == MaterialNode::GlowTexture && !material.glowTexture)
            material.glow = math::Vec3(0.0f);
        else if(changedTexture == MaterialNode::GlowTexture && MaterialGraph::getGlowStrength(material) == 0.0f)
            material.glow = math::Vec3(1.0f);

        for(const Share& share : k_shares)
        {
            const std::optional<MaterialNode> source = MaterialGraph::findSource(material, share.texture);
            const bool isChanged = changedTexture == share.texture || (changedTexture == MaterialNode::PackedTexture && source != share.texture);

            if(isChanged)
                material.*share.value = source ? 1.0f : MaterialFile{}.*share.value;
        }
    }

    void MaterialDocument::setState(const State& state, std::string_view label)
    {
        if(!m_open)
            return;

        auto change = std::make_unique<StateChange>(*this, m_state, state);
        change->redo();
        m_history.push(std::move(change), label);
    }

    void MaterialDocument::readParent(const std::filesystem::path& path)
    {
        m_parent = {};

        if(!path.empty())
            engine::assets::loadMaterial(path, m_parent);
    }

    MaterialFile MaterialDocument::followParent(const MaterialFile& material) const
    {
        return material.parent ? engine::assets::makeChildMaterial(m_parent, *material.parent) : material;
    }

    const ShaderNode* MaterialDocument::findBox(uint32_t box) const
    {
        const std::optional<engine::assets::ShaderGraph>& shader = m_state.material.shader;
        return shader ? shader->find(box) : nullptr;
    }

    void MaterialDocument::apply(const State& state)
    {
        m_state = {followParent(state.material), state.colorNode};
        ++m_revision;

        const MaterialFile& material = m_state.material;

        if(material.glow == m_glow.color * m_glow.strength)
            return;

        m_glow.strength = MaterialGraph::getGlowStrength(material);

        if(m_glow.strength > 0.0f)
            m_glow.color = material.glow / m_glow.strength;
    }
} //namespace vlx::editor
