#include "editor_launcher.hpp"
#include "project_list.hpp"
#include "projects_page.hpp"
#include "settings.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/diagnostics.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/platform/user_directory.hpp"
#include "vellumix/platform/window.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/title_bar.hpp"
#include "vellumix/ui/ui_renderer.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using vlx::folio::AfterOpen;
using vlx::folio::EditorLauncher;

namespace
{
    constexpr uint32_t k_width = 1000;
    constexpr uint32_t k_height = 672;
    constexpr float k_fontSize = 14.0f;
    constexpr float k_titleFontSize = 22.0f;
    constexpr double k_idleSeconds = 60.0;
    constexpr double k_retrySeconds = 0.05;
    constexpr double k_editorCheckSeconds = 1.0;

    std::filesystem::path getConfigPath(const char* fileName)
    {
        const std::filesystem::path directory = vlx::platform::getUserConfigDirectory();
        return directory.empty() ? directory : directory / "Vellumix" / "Folio" / fileName;
    }
} //namespace

int main(int argc, char** argv)
{
    const std::filesystem::path logDirectory = vlx::platform::getUserLogDirectory();

    const auto diagnostics = vlx::platform::Diagnostics::start({
        .program = "Vellumix Folio",
        .version = VLX_FOLIO_ENGINE_VERSION,
        .directory = logDirectory.empty() ? logDirectory : logDirectory / "Vellumix" / "Folio" / "Logs"
    });

    vlx::folio::ProjectList projects(getConfigPath("projects.json"));
    projects.load();

    vlx::folio::SettingsFile settings(getConfigPath("settings.json"));
    settings.load();

    const std::vector<std::string> arguments = vlx::platform::getArguments(argc, argv);
    vlx::project::Project startProject;
    const bool startProjectFailed = !arguments.empty() && !vlx::project::loadProject(vlx::core::fromUtf8(arguments.front()), startProject);

    if(!arguments.empty() && !startProjectFailed)
        projects.add(startProject);

    vlx::platform::WindowDesc windowDesc;
    windowDesc.title = "Vellumix Folio";
    windowDesc.width = k_width;
    windowDesc.height = k_height;
    windowDesc.hiddenOnCreation = true;
    windowDesc.resizable = false;
    windowDesc.scaleToMonitor = true;
    windowDesc.customTitleBar = true;
    windowDesc.darkFrame = true;

    auto window = vlx::platform::Window::create(windowDesc);

    if(!window)
        return 1;

    vlx::gpu::DeviceDesc deviceDesc;
    deviceDesc.applicationName = "Vellumix Folio";
#ifdef VLX_DEBUG
    deviceDesc.useValidation = true;
#endif

    auto device = vlx::gpu::Device::create(deviceDesc);

    if(!device)
        return 1;

    auto swapchain = vlx::gpu::Swapchain::create(*device, *window);

    if(!swapchain)
        return 1;

    auto renderGraph = vlx::graph::RenderGraph::create(*device, *swapchain);

    if(!renderGraph)
        return 1;

    auto renderer = vlx::ui::UiRenderer::create(*device, swapchain->getImageFormat());

    if(!renderer)
        return 1;

    uint32_t startWidth{0};
    uint32_t startHeight{0};
    window->windowSize(startWidth, startHeight);

    const float scale = static_cast<float>(startWidth) / static_cast<float>(k_width);
    auto font = vlx::ui::Font::load(vlx::ui::Font::getDefaultPath(), k_fontSize, scale);
    auto titleFont = vlx::ui::Font::load(vlx::ui::Font::getDefaultPath(), k_titleFontSize, scale);

    if(!font || !titleFont)
        return 1;

    const vlx::math::Vec2 size(k_width, k_height);

    vlx::ui::Canvas canvas;
    vlx::ui::Root root;
    root.setSize(size);
    root.setFont(*font);
    root.setLayout({vlx::ui::Direction::Column});

    auto& titleBar = root.add<vlx::ui::TitleBar>(*window);
    titleBar.setTitle(windowDesc.title);
    titleBar.setVisible(window->hasCustomTitleBar());

    EditorLauncher launcher;

    bool opened = false;

    auto& page = root.add<vlx::folio::ProjectsPage>(projects, launcher, settings, *titleFont);
    page.setStretch(1.0f);
    page.onOpened = [&opened]
    {
        opened = true;
    };

    if(startProjectFailed)
        page.setMessage("Could not read the project file Folio was started with");

    bool drawn = false;

    auto pass = std::make_unique<vlx::graph::RenderGraphPass>();
    pass->name = "Folio UI";
    pass->color = renderGraph->getBackbuffer();
    pass->clear = {0.013f, 0.015f, 0.019f, 1.0f};
    pass->execute = [&](vlx::gpu::CommandList& commands)
    {
        drawn = true;
        renderer->render(commands, canvas.getDrawData(), size);
    };

    renderGraph->addPass(std::move(pass));

    window->show();

    uint32_t drawnWidth{0};
    uint32_t drawnHeight{0};
    bool wasFocused = true;

    while(!window->shouldClose())
    {
        const AfterOpen afterOpen = settings.getSettings().afterOpen;

        if(std::exchange(opened, false))
        {
            if(afterOpen == AfterOpen::Close)
                break;

            if(afterOpen == AfterOpen::Minimize)
                window->minimize();
        }

        const bool wasRunning = launcher.getState() == EditorLauncher::State::Running;
        launcher.update();
        page.update();

        if(wasRunning && launcher.getState() == EditorLauncher::State::Failed && afterOpen == AfterOpen::Minimize)
            window->restore();

        const bool editorRunning = launcher.getState() == EditorLauncher::State::Running;

        uint32_t width{0};
        uint32_t height{0};
        window->framebufferSize(width, height);

        double waitSeconds = editorRunning ? k_editorCheckSeconds : k_idleSeconds;

        if(!window->isMinimized() && width > 0 && height > 0)
        {
            if(width != drawnWidth || height != drawnHeight)
                root.requestRedraw();

            if(root.needsRedraw())
            {
                drawn = false;
                root.draw(canvas);
                renderGraph->execute();
                drawnWidth = width;
                drawnHeight = height;

                if(!drawn)
                {
                    root.requestRedraw();
                    waitSeconds = k_retrySeconds;
                }
            }
        }

        window->waitEvents(std::min(waitSeconds, root.getSecondsUntilUpdate()));

        uint32_t windowWidth{0};
        uint32_t windowHeight{0};
        window->windowSize(windowWidth, windowHeight);

        if(windowWidth > 0)
        {
            const float windowScale = static_cast<float>(windowWidth) / static_cast<float>(k_width);
            titleBar.update(windowScale);
            root.handleInput(window->getInput(), windowScale);
        }

        const bool focused = window->isFocused();

        if(!focused || window->wasTitleBarPressed())
            root.closePopups();

        if(focused && !wasFocused)
            page.checkFiles();

        wasFocused = focused;

        window->setCursorShape(root.getCurrentCursor());
    }

    device->waitIdle();
}
