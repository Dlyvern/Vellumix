#include "engine/assets/material_parent.hpp"

#include <algorithm>

namespace vlx::engine::assets
{
    void MaterialParent::change(const ShaderNode& box, const ShaderValue& value)
    {
        reset(box.name);
        changes.insert(std::ranges::lower_bound(changes, box.name, {}, &Change::name), Change{box.id, box.name, value});
    }

    void MaterialParent::reset(std::string_view name)
    {
        std::erase_if(changes, [name](const Change& change) { return change.name == name; });
    }

    bool MaterialParent::isChanged(const ShaderNode& box) const
    {
        return std::ranges::any_of(changes, [&box](const Change& change) { return change.name == box.name && box.accepts(change.value); });
    }

    void MaterialParent::applyTo(ShaderGraph& graph)
    {
        for(Change& change : changes)
        {
            ShaderNode* box = findBox(change, graph);

            if(!box || !box->accepts(change.value))
                continue;

            box->setValue(change.value);
            change.box = box->id;
            change.name = box->name;
        }

        std::ranges::stable_sort(changes, {}, &Change::name);
    }

    bool MaterialParent::hasChange(std::string_view name) const
    {
        return std::ranges::any_of(changes, [name](const Change& change) { return change.name == name; });
    }

    ShaderNode* MaterialParent::findBox(const Change& change, ShaderGraph& graph) const
    {
        if(ShaderNode* box = graph.findNamed(change.name))
            return box;

        ShaderNode* renamed = graph.find(change.box);
        return renamed && !renamed->name.empty() && !hasChange(renamed->name) ? renamed : nullptr;
    }
} //namespace vlx::engine::assets
