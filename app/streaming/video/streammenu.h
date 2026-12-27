#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "SDL_compat.h"
#include <SDL_ttf.h>

// The panel that opens over the video while streaming. The streaming loop owns
// StreamMenu and handles input. It hands immutable snapshots to the overlay
// worker, which draws them, so no menu work happens on the video path.
namespace Overlay {

// One second of stream performance
struct PerformanceSample {
    float receivedFps = 0, renderedFps = 0;
    float networkMs = 0, hostMs = 0, decodeMs = 0;
    float queueMs = 0, renderMs = 0;
    float megabits = 0;
    float networkLossPercent = 0, pacingLossPercent = 0;
};

// The video thread adds one sample per second. The menu copies them while it is open.
class PerformanceHistory
{
public:
    static constexpr size_t Capacity = 60;

    void add(const PerformanceSample& sample)
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        if (m_Samples.size() == Capacity) m_Samples.pop_front();
        m_Samples.push_back(sample);
    }

    std::vector<PerformanceSample> copy()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return {m_Samples.begin(), m_Samples.end()};
    }

private:
    std::mutex m_Lock;
    std::deque<PerformanceSample> m_Samples;
};

// A warning or error from the log. Repeats of the same message share one entry.
struct Problem {
    std::string time; // When it last happened
    std::string text;
    bool error = false;
    unsigned count = 1;
};

enum class MenuInput { Up, Down, PreviousTab, NextTab, Select, Back };
enum class MenuTab { Controls, Settings, Performance, Problems, Count };
enum class MenuAction { None, Screenshot, ToggleStats, ToggleTimingGraph, ToggleMouseMode, Disconnect, Close };

struct MenuControl {
    MenuAction action;
    std::string label, value;
};

struct MenuSnapshot {
    MenuTab tab = MenuTab::Controls;
    int selected = 0; // Controls
    int scroll = 0;   // The first visible row of the other tabs
    std::vector<MenuControl> controls;
    std::vector<std::pair<std::string, std::string>> settings;
    std::vector<PerformanceSample> performance; // Oldest first
    std::vector<Problem> problems;              // Newest first
    std::string hint;                           // Which buttons to use
};

class StreamMenu
{
public:
    static constexpr int VisibleSettings = 17;

    bool isOpen() const { return m_Open; }
    void open();
    void close() { m_Open = false; }
    // Updates the position in the menu and returns what the user chose.
    // The data has the rows that are on screen.
    MenuAction input(MenuInput input, const MenuSnapshot& data);
    // Fills in the position, for drawing.
    void place(MenuSnapshot& data);

private:
    int lastRow(const MenuSnapshot& data) const;

    bool m_Open = false;
    MenuTab m_Tab = MenuTab::Controls;
    std::array<int, size_t(MenuTab::Count)> m_Rows{};
};

// Right side, vertically centered, so that the stats in the top left stay visible.
inline SDL_Point menuPosition(int displayWidth, int displayHeight, int width, int height)
{
    const int margin = displayHeight / 36;
    return {SDL_max(0, displayWidth - width - margin), SDL_max(0, (displayHeight - height) / 2)};
}

SDL_Surface* renderStreamMenu(TTF_Font* font, const MenuSnapshot& menu, double scale);

}
