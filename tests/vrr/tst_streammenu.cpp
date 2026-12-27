#include "assertions.h"
#include "overlaymanager.h"
#include "diagnostics/sessionlog.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>

using namespace Overlay;
using namespace std::chrono_literals;

static MenuSnapshot content(int problems = 3)
{
    MenuSnapshot menu;
    menu.controls = {{MenuAction::Screenshot, "Take a screenshot", "Saved in Pictures"},
                     {MenuAction::ToggleStats, "Performance stats", "Off"},
                     {MenuAction::ToggleTimingGraph, "Frametime graph", "On"},
                     {MenuAction::ToggleMouseMode, "Mouse mode", "Games"},
                     {MenuAction::Disconnect, "Disconnect", "The game keeps running"},
                     {MenuAction::Close, "Close this menu", ""}};
    menu.settings = {{"Host PC", "LIVING-ROOM-PC"}, {"Resolution", "3840 x 2160"}, {"Frame rate", "120 FPS"},
                     {"Display refresh rate", "120 Hz"}, {"Bitrate limit", "150 Mbps"}, {"Video codec", "HEVC (H.265)"},
                     {"HDR", "On"}, {"YUV 4:4:4", "Off"}, {"Audio", "7.1 surround"}, {"Display mode", "Fullscreen"},
                     {"V-Sync", "On"}, {"VRR", "On, but not used in this stream"}, {"Ultra Low Latency", "Off"},
                     {"FSR Frame Smoothing", "Off"}, {"Video decoding", "Hardware"}, {"Renderer", "D3D11VA"}};
    for (int i = 0; i < 60; ++i) {
        PerformanceSample s;
        s.receivedFps = i == 40 ? 96 : 119.5f + (i % 3) * 0.3f;
        s.renderedFps = i == 40 ? 84 : 119 + (i % 4) * 0.2f;
        s.networkMs = 2 + (i % 5 == 0); s.hostMs = 5.2f + float(std::sin(i / 3.0)); s.decodeMs = 3.1f + (i == 40 ? 6 : 0);
        s.queueMs = 1.4f; s.renderMs = 0.6f; s.megabits = 120 + 20 * float(std::sin(i / 6.0));
        s.networkLossPercent = i == 40 ? 4.5f : 0; s.pacingLossPercent = i == 41 ? 1.5f : 0;
        menu.performance.push_back(s);
    }
    for (int i = 0; i < problems; ++i) {
        menu.problems.push_back({"21:04:1" + std::to_string(i), i % 3 == 1 ? "Failed to open gamepad: device busy" :
            "A much longer message that has to wrap onto several lines of the panel, because the renderer explains what "
            "it tried before it gave up and which fallback it uses now", i % 3 == 1, unsigned(i % 3 == 0 ? 12 : 1)});
    }
    menu.hint = "L1/R1: Switch page     Cross: Select     Circle: Close";
    return menu;
}

static void testNavigation()
{
    StreamMenu menu;
    auto data = content(3);
    menu.open();
    menu.place(data);
    assert(menu.isOpen() && data.tab == MenuTab::Controls && data.selected == 0);
    assert(menu.input(MenuInput::Select, data) == MenuAction::Screenshot);
    menu.input(MenuInput::Up, data); // Wraps to the last control
    assert(menu.input(MenuInput::Select, data) == MenuAction::Close);
    menu.input(MenuInput::Up, data);
    assert(menu.input(MenuInput::Select, data) == MenuAction::Disconnect);

    menu.input(MenuInput::NextTab, data);
    menu.place(data);
    assert(data.tab == MenuTab::Settings);
    menu.input(MenuInput::Down, data); // Everything fits, so nothing scrolls
    menu.place(data);
    assert(data.scroll == 0 && menu.input(MenuInput::Select, data) == MenuAction::None);

    menu.input(MenuInput::NextTab, data);
    menu.input(MenuInput::NextTab, data);
    for (int i = 0; i < 10; ++i) menu.input(MenuInput::Down, data);
    menu.place(data);
    assert(data.tab == MenuTab::Problems && data.scroll == 2); // Stops at the end
    auto fewer = content(1);
    menu.place(fewer);
    assert(fewer.scroll == 0);

    menu.input(MenuInput::NextTab, data);
    menu.place(data);
    assert(data.tab == MenuTab::Controls && data.selected == 4); // Remembered
    menu.input(MenuInput::PreviousTab, data);
    menu.place(data);
    assert(data.tab == MenuTab::Problems);
    assert(menu.input(MenuInput::Back, data) == MenuAction::Close);

    menu.open(); // Always starts from the first page
    menu.place(data);
    assert(data.tab == MenuTab::Controls && data.selected == 0);
}

static void testSessionLog()
{
    auto& log = SessionLog::get();
    log.add(true, "1", "before the stream");
    log.start();
    assert(log.copy().empty());
    log.add(false, "2", "slow\n");
    log.add(true, "3", "broken");
    log.add(false, "4", "slow");
    log.add(false, "5", " \n");
    auto problems = log.copy();
    assert(problems.size() == 2 && problems[0].text == "slow" && problems[0].count == 2 && problems[0].time == "4");
    assert(problems[1].error);
    for (int i = 0; i < 1000; ++i) log.add(false, "6", "message " + std::to_string(i));
    problems = log.copy();
    assert(problems.size() == SessionLog::Capacity && problems[0].text == "message 999");
    std::string wide = "x";
    while (wide.size() < 1000) wide += "\xC3\xA9";
    log.add(false, "7", wide);
    const auto shortened = log.copy()[0].text;
    assert(shortened.size() == SessionLog::MaxLength - 1 && (shortened.back() & 0xC0) == 0x80);
    log.stop();
    log.add(true, "8", "after the stream");
    assert(log.copy()[0].time == "7");
    log.start();
    assert(log.copy().empty());
    log.stop();
}

static void testHistory()
{
    PerformanceHistory history;
    for (int i = 0; i < 100; ++i) {
        PerformanceSample s;
        s.receivedFps = float(i);
        history.add(s);
    }
    const auto samples = history.copy();
    assert(samples.size() == PerformanceHistory::Capacity && samples.front().receivedFps == 40 && samples.back().receivedFps == 99);
}

class Presenter : public IOverlayRenderer {
public:
    Presenter(OverlayManager& manager, bool supported) : manager(manager), supported(supported) {}
    ~Presenter() override { SDL_FreeSurface(surface); }
    bool supportsMenu() const override { return supported; }
    void notifyOverlayUpdated(OverlayType type) override
    {
        auto* updated = manager.getUpdatedOverlaySurface(type);
        std::lock_guard<std::mutex> guard(lock);
        if (type != OverlayMenu) { SDL_FreeSurface(updated); return; }
        SDL_FreeSurface(surface);
        surface = updated;
        ++updates;
        ready.notify_all();
    }
    void await(unsigned count)
    {
        std::unique_lock<std::mutex> guard(lock);
        assert(ready.wait_for(guard, 5s, [&] { return updates >= count; }));
    }
    OverlayManager& manager;
    const bool supported;
    std::mutex lock;
    std::condition_variable ready;
    SDL_Surface* surface = nullptr;
    unsigned updates = 0;
};

static void testRendering()
{
    OverlayManager manager;
    assert(!manager.isMenuSupported());
    {
        Presenter other(manager, false);
        manager.setOverlayRenderer(&other);
        assert(!manager.isMenuSupported());
        manager.setOverlayRenderer(nullptr);
    }
    Presenter presenter(manager, true);
    manager.setOutputSize(3840, 2160);
    manager.setOverlayRenderer(&presenter);
    assert(manager.isMenuSupported() && !manager.isOverlayEnabled(OverlayMenu));
    presenter.await(1);
    assert(!presenter.surface); // Nothing is drawn or uploaded while the menu is closed

    const auto preview = qEnvironmentVariable("MOONLIGHT_MENU_TEST_PREVIEW");
    for (bool hdr : {false, true}) {
        if (hdr) {
            const unsigned before = presenter.updates;
            manager.setHdrOutput(true);
            presenter.await(before + 1);
        }
        for (int tab = 0; tab < int(MenuTab::Count); ++tab) {
            auto menu = std::make_shared<MenuSnapshot>(content(8));
            menu->tab = MenuTab(tab);
            menu->selected = tab == 0 ? 1 : 0;
            const unsigned before = presenter.updates;
            const auto started = std::chrono::steady_clock::now();
            manager.setMenu(menu);
            const auto handedOver = std::chrono::steady_clock::now();
            presenter.await(before + 1);
            const auto drawn = std::chrono::steady_clock::now();
            const auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
            std::cout << (hdr ? "HDR" : "SDR") << " page " << tab << ": hand-over " << ms(handedOver - started)
                      << " ms, worker " << ms(drawn - started) << " ms\n";
            std::lock_guard<std::mutex> guard(presenter.lock);
            assert(presenter.surface && presenter.surface->w == 1800 && presenter.surface->h == 1920);
            const auto at = menuPosition(3840, 2160, presenter.surface->w, presenter.surface->h);
            assert(at.x == 3840 - 1800 - 60 && at.y == 120);
            if (!preview.isEmpty() && !hdr) {
                assert(SDL_SaveBMP(presenter.surface, qPrintable(preview + QString::number(tab) + ".bmp")) == 0);
            }
        }
    }

    // It also has to survive empty data and fit a small window
    manager.setOutputSize(640, 480);
    for (int tab = 0; tab < int(MenuTab::Count); ++tab) {
        auto menu = std::make_shared<MenuSnapshot>();
        menu->tab = MenuTab(tab);
        const unsigned before = presenter.updates;
        manager.setMenu(menu);
        presenter.await(before + 1);
    }
    {
        std::lock_guard<std::mutex> guard(presenter.lock);
        assert(presenter.surface && presenter.surface->w <= 640 && presenter.surface->h <= 480);
    }
    const unsigned before = presenter.updates;
    manager.setMenu(nullptr);
    presenter.await(before + 1);
    assert(!presenter.surface && !manager.isOverlayEnabled(OverlayMenu));
    manager.setOverlayRenderer(nullptr);
}

int main()
{
    testNavigation();
    testSessionLog();
    testHistory();
    testRendering();
    std::cout << "Stream menu tests passed\n";
    return 0;
}
