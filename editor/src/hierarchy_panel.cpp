#include "hierarchy_panel.hpp"

#include "engine/components/name.hpp"
#include "engine/components/static_mesh.hpp"

#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string_view>

namespace vlx::editor
{
    namespace
    {
        bool containsIgnoreCase(std::string_view text, std::string_view pattern)
        {
            if(pattern.empty())
                return true;

            const auto it = std::search(text.begin(), text.end(), pattern.begin(), pattern.end(), [](char a, char b)
            {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            });

            return it != text.end();
        }

        std::string withSeparators(uint32_t value)
        {
            std::string digits = std::to_string(value);

            for(int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3)
                digits.insert(static_cast<size_t>(i), ",");

            return digits;
        }

        std::string_view displayName(const std::string* name, engine::Entity entity, std::array<char, 32>& fallback)
        {
            if(name && !name->empty())
                return *name;

            const int length = std::snprintf(fallback.data(), fallback.size(), "Entity %u", entity.getId().index);
            return std::string_view(fallback.data(), static_cast<size_t>(std::max(length, 0)));
        }

        bool sameEntity(engine::Entity a, engine::Entity b)
        {
            return a.getScene() == b.getScene() && a.getId() == b.getId();
        }
    } //namespace

    bool HierarchyPanel::takeFocusRequest()
    {
        const bool requested = m_focusRequested;
        m_focusRequested = false;
        return requested;
    }

    void HierarchyPanel::setScene(engine::Scene* scene)
    {
        m_scene = scene;
        m_selected = {};
        m_deletePending = {};
        m_createPending = false;
        m_rows.clear();
    }

    void HierarchyPanel::select(engine::Entity entity)
    {
        m_selected = entity;
        m_scrollToSelected = true;
    }

    void HierarchyPanel::draw(bool* open, engine::Entity& selected)
    {
        if(!sameEntity(selected, m_selected))
            select(selected);

        if(!m_selected.isValid())
            m_selected = {};

        drawWindow(open);

        selected = m_selected;
    }

    void HierarchyPanel::drawWindow(bool* open)
    {
        if(!ImGui::Begin("Hierarchy", open))
        {
            ImGui::End();
            return;
        }

        if(!m_scene)
        {
            ImGui::TextDisabled("No scene");
            ImGui::End();
            return;
        }

        drawToolbar();
        rebuildRows();
        drawList();
        drawFooter();

        ImGui::End();

        applyPendingActions();
    }

    void HierarchyPanel::drawToolbar()
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const char* filterLabels[] = {"All", "Meshes"};

        const float buttonWidth = ImGui::GetFrameHeight();
        const float filterWidth = ImGui::CalcTextSize("Meshes").x + ImGui::GetFrameHeight() + style.FramePadding.x * 2.0f;
        const float searchWidth = ImGui::GetContentRegionAvail().x - buttonWidth - filterWidth - style.ItemSpacing.x * 2.0f;

        ImGui::SetNextItemWidth(std::max(searchWidth, 40.0f));

        if(ImGui::InputTextWithHint("##search", "Search...", m_search.data(), m_search.size()))
            m_scrollToSelected = true;

        ImGui::SameLine();

        if(ImGui::Button("+", ImVec2(buttonWidth, 0.0f)))
            m_createPending = true;

        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Create empty entity");

        ImGui::SameLine();
        ImGui::SetNextItemWidth(filterWidth);

        int filter = static_cast<int>(m_filter);

        if(ImGui::Combo("##filter", &filter, filterLabels, IM_ARRAYSIZE(filterLabels)))
        {
            m_filter = static_cast<Filter>(filter);
            m_scrollToSelected = true;
        }
    }

    void HierarchyPanel::rebuildRows()
    {
        m_rows.clear();

        const std::string_view search(m_search.data());
        std::array<char, 32> fallback{};

        m_scene->eachEntity([&](engine::Entity entity)
        {
            const bool hasMesh = entity.get<engine::components::StaticMesh>() != nullptr;

            if(m_filter == Filter::Meshes && !hasMesh)
                return;

            const engine::components::Name* name = entity.get<engine::components::Name>();
            const std::string* nameValue = name ? &name->value : nullptr;

            if(!containsIgnoreCase(displayName(nameValue, entity, fallback), search))
                return;

            m_rows.push_back({entity, nameValue, hasMesh});
        });
    }

    void HierarchyPanel::drawList()
    {
        const float footerHeight = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f + 1.0f;

        if(!ImGui::BeginChild("##entities", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_None, ImGuiWindowFlags_NoNav))
        {
            ImGui::EndChild();
            return;
        }

        const int selectedRow = findRow(m_selected);

        handleKeyboard(selectedRow);

        const int currentRow = findRow(m_selected);

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(m_rows.size()));

        if(m_scrollToSelected && currentRow >= 0)
            clipper.IncludeItemByIndex(currentRow);

        while(clipper.Step())
        {
            for(int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                drawRow(i, currentRow);
        }

        if(currentRow < 0)
            m_scrollToSelected = false;

        if(ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
            m_selected = {};

        if(ImGui::BeginPopupContextWindow("##listMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if(ImGui::MenuItem("Create Empty"))
                m_createPending = true;

            ImGui::EndPopup();
        }

        ImGui::EndChild();
    }

    void HierarchyPanel::drawRow(int index, int selectedRow)
    {
        const Row& row = m_rows[static_cast<size_t>(index)];
        const bool selected = index == selectedRow;

        const float lineHeight = ImGui::GetTextLineHeight();
        const float rowHeight = lineHeight + 4.0f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGui::PushID(static_cast<int>(row.entity.getId().index));

        if(ImGui::Selectable("##row", selected, ImGuiSelectableFlags_None, ImVec2(0.0f, rowHeight)))
            m_selected = row.entity;

        if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            m_selected = row.entity;
            m_focusRequested = true;
        }

        if(selected && m_scrollToSelected)
        {
            ImGui::SetScrollHereY();
            m_scrollToSelected = false;
        }

        if(ImGui::BeginPopupContextItem("##rowMenu"))
        {
            m_selected = row.entity;

            if(ImGui::MenuItem("Delete", "Del"))
                m_deletePending = row.entity;

            ImGui::EndPopup();
        }

        ImGui::PopID();

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);

        const float iconSize = lineHeight * 0.6f;
        const float iconX = origin.x + 4.0f;
        const float centerY = origin.y + rowHeight * 0.5f;

        if(row.hasMesh)
            drawList->AddRect(ImVec2(iconX, centerY - iconSize * 0.5f), ImVec2(iconX + iconSize, centerY + iconSize * 0.5f), iconColor, 1.0f, 1.0f);
        else
            drawList->AddCircle(ImVec2(iconX + iconSize * 0.5f, centerY), iconSize * 0.45f, iconColor, 12, 1.0f);

        std::array<char, 32> fallback{};
        const std::string_view label = displayName(row.name, row.entity, fallback);
        const ImU32 labelColor = row.name && !row.name->empty() ? textColor : iconColor;

        drawList->AddText(ImVec2(iconX + iconSize + 6.0f, centerY - lineHeight * 0.5f), labelColor, label.data(), label.data() + label.size());
    }

    void HierarchyPanel::drawFooter()
    {
        ImGui::Separator();

        const std::string total = withSeparators(m_scene->getEntityCount());
        std::string text = isFiltered() ? withSeparators(static_cast<uint32_t>(m_rows.size())) + " of " + total + " entities" : total + " entities";

        if(m_selected.isValid())
            text += " \xC2\xB7 1 selected";

        ImGui::TextDisabled("%s", text.c_str());
    }

    void HierarchyPanel::handleKeyboard(int selectedRow)
    {
        if(!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::GetIO().WantTextInput || m_rows.empty())
            return;

        const int last = static_cast<int>(m_rows.size()) - 1;
        int target = selectedRow;

        if(ImGui::IsKeyPressed(ImGuiKey_UpArrow))
            target = selectedRow < 0 ? 0 : std::max(selectedRow - 1, 0);
        else if(ImGui::IsKeyPressed(ImGuiKey_DownArrow))
            target = selectedRow < 0 ? 0 : std::min(selectedRow + 1, last);
        else if(ImGui::IsKeyPressed(ImGuiKey_Home))
            target = 0;
        else if(ImGui::IsKeyPressed(ImGuiKey_End))
            target = last;

        if(target != selectedRow)
            select(m_rows[static_cast<size_t>(target)].entity);

        if(ImGui::IsKeyPressed(ImGuiKey_Delete, false) && m_selected.isValid())
            m_deletePending = m_selected;
    }

    void HierarchyPanel::applyPendingActions()
    {
        if(m_deletePending.isValid())
        {
            if(sameEntity(m_deletePending, m_selected))
                m_selected = {};

            m_deletePending.destroy();
        }

        m_deletePending = {};

        if(m_createPending && m_scene)
        {
            engine::Entity entity = m_scene->createEntity();
            entity.add<engine::components::Name>(engine::components::Name{"Entity"});
            select(entity);
        }

        m_createPending = false;
    }

    int HierarchyPanel::findRow(engine::Entity entity) const
    {
        if(!entity.isValid())
            return -1;

        for(size_t i = 0; i < m_rows.size(); ++i)
        {
            if(sameEntity(m_rows[i].entity, entity))
                return static_cast<int>(i);
        }

        return -1;
    }

    bool HierarchyPanel::isFiltered() const
    {
        return m_search[0] != '\0' || m_filter != Filter::All;
    }
} //namespace vlx::editor
