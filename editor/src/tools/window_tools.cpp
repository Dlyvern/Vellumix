#include "tools/window_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"
#include "tools/window_capture_run.hpp"

#include "editor.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr uint32_t k_defaultMaxWidth = 1920;
        constexpr uint32_t k_minWidth = 64;
        constexpr uint32_t k_framesAfterCommand = 3;
    } //namespace

    void addWindowTools(ToolRegistry& tools, Editor& editor, WindowCapture& capture, const platform::Window& window, core::ThreadPool& threadPool, bool hidden)
    {
        tools.add({
            .name = "window_capture",
            .description = "Picture of the whole editor window as PNG, with title bar, panels and an open dialog. Also works while the window is hidden or covered, but not while it is minimized. Waits until the textures and the small pictures of the assets are there. For small text take one panel instead of the whole window: it comes in full size. Open menus, lists and tooltips are missing, because the editor closes them while its window has no focus. For the 3D picture alone use viewport_capture.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "panel": {"type": "string", "description": "Only this panel, for example Inspector, Hierarchy, Content Browser, Stats or Viewport. An open dialog covers it here too. It must be visible, see command_run"},
                    "file": {"type": "string", "description": "Save the picture in full size here instead of returning it. Absolute path that ends with .png, outside the project. Folders are created, a file with the same name is replaced"},
                    "max_width": {"type": "integer", "minimum": 64, "description": "Wider pictures are scaled down to this width, default 1920. Not used with file"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                WindowCaptureRun::Desc desc;
                desc.panel = arguments.value("panel", std::string());
                desc.maxWidth = k_defaultMaxWidth;
                read(arguments, "max_width", desc.maxWidth);
                desc.maxWidth = std::max(desc.maxWidth, k_minWidth);

                if(arguments.contains("file"))
                {
                    desc.file = readPath(arguments, "file");

                    if(desc.file.extension() != ".png")
                        return ToolResult::error("file must end with .png");
                }

                auto run = std::make_shared<WindowCaptureRun>(desc, editor, capture, window, threadPool);

                if(!desc.file.empty())
                    std::filesystem::create_directories(desc.file.parent_path());

                return ToolResult::deferred([run = std::move(run)] { return run->update(); });
            }
        });

        tools.add({
            .name = "command_run",
            .description = "Run a command from the menus of the editor, for example \"Settings...\", \"Build Game...\", \"Undo\", \"Play\" or \"Reset Layout\". Without a name it lists all commands: enabled = can be run now, checked = switched on. The name of a panel shows this panel, or closes it when it is already visible. Then look at the result with window_capture. While a dialog is open only \"Close Dialog\" works, it does the same as Escape. Commands run only in a hidden editor of your own, see editor_launch; in an editor the user opened they can only be listed. They do the real thing: \"Save Scene\" writes into the project.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "name": {"type": "string", "description": "Exactly as in the list, also with the dots"}
                }
            })",
            .run = [&editor, hidden](const nlohmann::json& arguments)
            {
                const std::vector<ui::Action*> commands = editor.getUi().getCommands();

                if(!arguments.contains("name"))
                {
                    nlohmann::json list = nlohmann::json::array();

                    for(const ui::Action* command : commands)
                    {
                        nlohmann::json& entry = list.emplace_back(nlohmann::json{{"name", command->getText()}, {"enabled", command->isEnabled()}});

                        if(command->isChecked())
                            entry["checked"] = true;

                        if(const std::string shortcut = command->getShortcutText(); !shortcut.empty())
                            entry["shortcut"] = shortcut;
                    }

                    return toResult({{"commands", list}, {"dialog_open", editor.getUi().isDialogOpen()}, {"playing", editor.isPlaying()}});
                }

                const std::string name = arguments.at("name").get<std::string>();
                const auto command = std::ranges::find(commands, name, [](const ui::Action* action) { return action->getText(); });

                if(!hidden)
                    return ToolResult::error("The user can see this editor, so commands do not run here. Start a hidden one with editor_launch");

                if(command == commands.end())
                    return ToolResult::error(std::format("There is no command \"{}\", call command_run without a name to see them", name));

                if(!(*command)->isEnabled())
                    return ToolResult::error(std::format("\"{}\" can not be run now, its menu entry is grey", name));

                if(editor.getUi().isDialogOpen() && name != EditorUi::k_closeDialogText)
                    return ToolResult::error(std::format("A dialog is open. Close it first with \"{}\"", EditorUi::k_closeDialogText));

                (*command)->trigger();

                return ToolResult::deferred([&editor, name, frames = 0u]() mutable -> std::optional<ToolResult>
                {
                    if(++frames <= k_framesAfterCommand)
                        return std::nullopt;

                    return toResult({{"ran", name}, {"dialog_open", editor.getUi().isDialogOpen()}, {"playing", editor.isPlaying()}});
                });
            }
        });
    }
} //namespace vlx::editor::tools
