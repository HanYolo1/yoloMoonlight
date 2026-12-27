#include "streammenu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Overlay;

void StreamMenu::open()
{
    m_Open = true;
    m_Tab = MenuTab::Controls;
    m_Rows.fill(0);
}

int StreamMenu::lastRow(const MenuSnapshot& data) const
{
    switch (m_Tab) {
    case MenuTab::Controls: return std::max(0, int(data.controls.size()) - 1);
    case MenuTab::Settings: return std::max(0, int(data.settings.size()) - VisibleSettings);
    case MenuTab::Problems: return std::max(0, int(data.problems.size()) - 1);
    default: return 0;
    }
}

MenuAction StreamMenu::input(MenuInput input, const MenuSnapshot& data)
{
    constexpr int tabs = int(MenuTab::Count);
    int& row = m_Rows[size_t(m_Tab)];
    const int last = lastRow(data);
    row = std::min(row, last);
    switch (input) {
    case MenuInput::Up:
        // Only the controls wrap around. The other tabs are read from the top.
        row = row > 0 ? row - 1 : m_Tab == MenuTab::Controls ? last : 0;
        break;
    case MenuInput::Down:
        row = row < last ? row + 1 : m_Tab == MenuTab::Controls ? 0 : last;
        break;
    case MenuInput::PreviousTab:
        m_Tab = MenuTab((int(m_Tab) + tabs - 1) % tabs);
        break;
    case MenuInput::NextTab:
        m_Tab = MenuTab((int(m_Tab) + 1) % tabs);
        break;
    case MenuInput::Select:
        if (m_Tab == MenuTab::Controls && row < int(data.controls.size())) return data.controls[size_t(row)].action;
        break;
    case MenuInput::Back:
        return MenuAction::Close;
    }
    return MenuAction::None;
}

void StreamMenu::place(MenuSnapshot& data)
{
    int& row = m_Rows[size_t(m_Tab)];
    row = std::min(row, lastRow(data));
    data.tab = m_Tab;
    data.selected = data.scroll = row;
}

namespace {

constexpr int Width = 900, Height = 960, Padding = 32;
constexpr int ContentTop = 118, FooterTop = Height - 62;

constexpr SDL_Color Background{16, 22, 31, 242}, Highlight{38, 66, 104, 255}, Line{52, 61, 75, 255};
constexpr SDL_Color Text{240, 243, 247, 255}, Muted{170, 180, 194, 255}, Accent{57, 135, 229, 255};
constexpr SDL_Color ErrorText{255, 128, 112, 255}, WarningText{250, 190, 90, 255};
// Checked for color blindness and contrast on this background
constexpr SDL_Color Series[]{{57, 135, 229, 255}, {217, 89, 38, 255}, {25, 158, 112, 255}};

class Painter
{
public:
    Painter(SDL_Surface* surface, TTF_Font* font, double scale) : m_Surface(surface), m_Font(font), m_Scale(scale) {}

    int S(double value) const { return int(std::lround(value * m_Scale)); }

    // Coordinates are in 1080p units
    void fill(double x, double y, double w, double h, SDL_Color color)
    {
        SDL_Rect rect{S(x), S(y), S(x + w) - S(x), std::max(1, S(y + h) - S(y))};
        SDL_FillRect(m_Surface, &rect, SDL_MapRGBA(m_Surface->format, color.r, color.g, color.b, color.a));
    }

    double width(const std::string& text) const
    {
        int w = 0;
        TTF_SizeUTF8(m_Font, text.c_str(), &w, nullptr);
        return w / m_Scale;
    }

    // Draws one line, shortened to the available width
    void text(double x, double y, const std::string& value, SDL_Color color, double maxWidth, bool right = false)
    {
        std::string line = value;
        while (!line.empty() && width(line) > maxWidth) {
            // Drop the ellipsis from the last try and one more UTF-8 character
            if (line.size() > 3 && line.compare(line.size() - 3, 3, "...") == 0) line.resize(line.size() - 3);
            while (!line.empty() && (line.back() & 0xC0) == 0x80) line.pop_back();
            if (!line.empty()) line.pop_back();
            if (line.empty()) return;
            line += "...";
            if (line == "...") break;
        }
        if (line.empty()) return;
        if (auto* words = TTF_RenderUTF8_Blended(m_Font, line.c_str(), color)) {
            SDL_Rect at{right ? S(x) - words->w : S(x), S(y), words->w, words->h};
            SDL_BlitSurface(words, nullptr, m_Surface, &at);
            SDL_FreeSurface(words);
        }
    }

    // Returns the height of the wrapped text
    double wrapped(double x, double y, const std::string& value, SDL_Color color, double maxWidth, double maxHeight)
    {
        if (value.empty() || maxHeight <= 0) return 0;
        auto* words = TTF_RenderUTF8_Blended_Wrapped(m_Font, value.c_str(), color, Uint32(S(maxWidth)));
        if (!words) return 0;
        const int lineHeight = TTF_FontLineSkip(m_Font);
        const int height = std::min(words->h, S(maxHeight) / lineHeight * lineHeight);
        SDL_Rect from{0, 0, words->w, height}, at{S(x), S(y), words->w, height};
        SDL_BlitSurface(words, &from, m_Surface, &at);
        SDL_FreeSurface(words);
        return height / m_Scale;
    }

    // Fills each pixel column from one sample to the next, which keeps the line connected at any slope
    void segment(double x0, double y0, double x1, double y1, SDL_Color color)
    {
        const Uint32 pixel = SDL_MapRGBA(m_Surface->format, color.r, color.g, color.b, 255);
        const int left = S(x0), right = std::max(left + 1, S(x1)), thickness = std::max(2, S(2.5));
        const double slope = (y1 - y0) * m_Scale / (right - left);
        for (int x = left; x < right; ++x) {
            const double a = y0 * m_Scale + slope * (x - left), b = a + slope;
            const int top = int(std::lround(std::min(a, b))) - thickness / 2;
            const int bottom = int(std::lround(std::max(a, b))) + (thickness + 1) / 2;
            SDL_Rect column{x - thickness / 2, top, thickness, bottom - top};
            SDL_FillRect(m_Surface, &column, pixel);
        }
    }

private:
    SDL_Surface* m_Surface;
    TTF_Font* m_Font;
    double m_Scale;
};

std::string format(const char* pattern, double value)
{
    char text[48];
    std::snprintf(text, sizeof(text), pattern, value);
    return text;
}

struct ChartSeries {
    const char* name;
    float PerformanceSample::*value;
};

// A round number at or above the value
double axisLimit(double value)
{
    const double magnitude = std::pow(10, std::floor(std::log10(std::max(value, 1e-3))));
    for (double step : {1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0}) {
        if (value <= step * magnitude * 1.0001) return step * magnitude;
    }
    return 10 * magnitude;
}

void drawChart(Painter& p, double top, double height, const char* title, const char* number, double minimumLimit,
               const std::vector<PerformanceSample>& samples, std::initializer_list<ChartSeries> series)
{
    constexpr double left = Padding, right = Width - Padding, axis = 74;
    p.text(left, top, title, Text, 300);

    // The legend also has the current values
    double x = right;
    for (int i = int(series.size()) - 1; i >= 0; --i) {
        const auto& item = series.begin()[i];
        std::string label = format(number, samples.back().*item.value);
        if (series.size() > 1) label = std::string(item.name) + " " + label;
        const double width = p.width(label);
        p.text(x, top, label, series.size() > 1 ? Muted : Text, width + 1, true);
        x -= width;
        if (series.size() > 1) {
            p.fill(x - 22, top + 13, 14, 5, Series[i]);
            x -= 46;
        }
    }

    double peak = minimumLimit;
    for (const auto& sample : samples) {
        for (const auto& item : series) peak = std::max(peak, double(sample.*item.value));
    }
    const double limit = axisLimit(peak);
    const double plotTop = top + 48, plotBottom = top + height - 24, plotLeft = left + axis;
    p.fill(plotLeft, plotTop, right - plotLeft, 1, Line);
    p.fill(plotLeft, plotBottom, right - plotLeft, 1, Line);
    p.text(plotLeft - 12, plotTop - 16, format("%g", limit), Muted, axis, true);
    p.text(plotLeft - 12, plotBottom - 16, "0", Muted, axis, true);

    const double step = (right - plotLeft) / double(PerformanceHistory::Capacity - 1);
    const size_t count = std::min(samples.size(), PerformanceHistory::Capacity);
    for (int s = int(series.size()) - 1; s >= 0; --s) {
        const auto value = series.begin()[s].value;
        for (size_t i = 1; i < count; ++i) {
            const auto xAt = [&](size_t n) { return right - step * double(count - 1 - n); };
            const auto yAt = [&](size_t n) {
                const double v = std::clamp(double(samples[samples.size() - count + n].*value), 0.0, limit);
                return plotBottom - v / limit * (plotBottom - plotTop);
            };
            p.segment(xAt(i - 1), yAt(i - 1), xAt(i), yAt(i), Series[s]);
        }
    }
}

void drawPerformance(Painter& p, const MenuSnapshot& menu)
{
    if (menu.performance.empty()) {
        p.text(Padding, ContentTop + 12, "Collecting data...", Muted, Width - 2 * Padding);
        return;
    }
    const auto& samples = menu.performance;
    constexpr double chart = 178;
    double top = ContentTop + 4;
    drawChart(p, top, chart, "Frames per second", "%.0f", 10, samples,
              {{"Received", &PerformanceSample::receivedFps}, {"Shown", &PerformanceSample::renderedFps}});
    drawChart(p, top += chart, chart, "Delay (ms)", "%.1f", 5, samples,
              {{"Network", &PerformanceSample::networkMs}, {"Host", &PerformanceSample::hostMs},
               {"Decode", &PerformanceSample::decodeMs}});
    drawChart(p, top += chart, chart, "Frames lost (%)", "%.1f", 1, samples,
              {{"Network", &PerformanceSample::networkLossPercent}, {"Pacing", &PerformanceSample::pacingLossPercent}});
    drawChart(p, top += chart, chart, "Video bitrate (Mbps)", "%.1f", 10, samples,
              {{"Bitrate", &PerformanceSample::megabits}});
    p.text(Padding, top + chart, "The last 60 seconds.   Frame queue " + format("%.1f ms", samples.back().queueMs) +
           ", render " + format("%.1f ms", samples.back().renderMs), Muted, Width - 2 * Padding);
}

void drawControls(Painter& p, const MenuSnapshot& menu)
{
    constexpr double row = 64;
    double y = ContentTop + 8;
    for (size_t i = 0; i < menu.controls.size(); ++i, y += row) {
        const auto& control = menu.controls[i];
        const bool selected = int(i) == menu.selected;
        if (selected) {
            p.fill(Padding - 16, y, Width - 2 * Padding + 32, row - 6, Highlight);
            p.fill(Padding - 16, y, 5, row - 6, Accent);
        }
        const double valueWidth = std::min(p.width(control.value) + 1, 420.0);
        p.text(Width - Padding, y + 13, control.value, selected ? Text : Muted, valueWidth, true);
        p.text(Padding, y + 13, control.label, Text, Width - 2 * Padding - valueWidth - 20);
    }
}

void drawSettings(Painter& p, const MenuSnapshot& menu)
{
    constexpr double row = 41;
    double y = ContentTop + 4;
    const size_t end = std::min(menu.settings.size(), size_t(menu.scroll + StreamMenu::VisibleSettings));
    for (size_t i = size_t(menu.scroll); i < end; ++i, y += row) {
        const auto& setting = menu.settings[i];
        const double valueWidth = std::min(p.width(setting.second) + 1, 520.0);
        p.text(Width - Padding, y, setting.second, Text, valueWidth, true);
        p.text(Padding, y, setting.first, Muted, Width - 2 * Padding - valueWidth - 20);
    }
    p.text(Padding, FooterTop - 50, "To change these, disconnect and open Settings.", Muted, Width - 2 * Padding);
}

void drawProblems(Painter& p, const MenuSnapshot& menu)
{
    if (menu.problems.empty()) {
        p.text(Padding, ContentTop + 12, "No warnings or errors since the stream started.", Muted, Width - 2 * Padding);
        return;
    }
    double y = ContentTop + 4;
    constexpr double bottom = FooterTop - 14, line = 34;
    for (size_t i = size_t(menu.scroll); i < menu.problems.size() && y + 2 * line <= bottom; ++i) {
        const auto& problem = menu.problems[i];
        std::string heading = problem.error ? "Error" : "Warning";
        if (problem.count > 1) heading += "  x" + std::to_string(problem.count);
        p.text(Padding, y, heading, problem.error ? ErrorText : WarningText, 500);
        p.text(Width - Padding, y, problem.time, Muted, 300, true);
        y += line;
        // One long message must not hide the others
        y += p.wrapped(Padding, y, problem.text, Text, Width - 2 * Padding, std::min(4 * line, bottom - y));
        y += 16;
    }
}

}

SDL_Surface* Overlay::renderStreamMenu(TTF_Font* font, const MenuSnapshot& menu, double scale)
{
    auto* surface = SDL_CreateRGBSurfaceWithFormat(0, int(std::lround(Width * scale)), int(std::lround(Height * scale)),
                                                   32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return nullptr;
    Painter p(surface, font, scale);
    p.fill(0, 0, Width, Height, Background);

    std::string names[size_t(MenuTab::Count)] = {"Controls", "Settings", "Performance", "Problems"};
    if (!menu.problems.empty()) names[size_t(MenuTab::Problems)] += " (" + std::to_string(menu.problems.size()) + ")";
    double x = Padding;
    for (size_t i = 0; i < size_t(MenuTab::Count); ++i) {
        const bool current = i == size_t(menu.tab);
        const double width = p.width(names[i]);
        p.text(x, 34, names[i], current ? Text : Muted, width + 1);
        if (current) p.fill(x, 78, width, 4, Accent);
        x += width + 44;
    }
    p.fill(0, 82, Width, 1, Line);

    switch (menu.tab) {
    case MenuTab::Controls: drawControls(p, menu); break;
    case MenuTab::Settings: drawSettings(p, menu); break;
    case MenuTab::Performance: drawPerformance(p, menu); break;
    case MenuTab::Problems: drawProblems(p, menu); break;
    default: break;
    }

    p.fill(0, FooterTop, Width, 1, Line);
    p.text(Padding, FooterTop + 14, menu.hint, Muted, Width - 2 * Padding);
    return surface;
}
