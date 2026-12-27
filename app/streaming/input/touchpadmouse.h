#pragma once

#include <cmath>
#include <cstdint>

// Turns touches on a controller's touchpad into trackpad gestures: one finger
// moves the pointer, two fingers scroll, and a tap clicks. It only does the
// arithmetic, so it must not depend on Qt, SDL or Limelight.
//
// All-zero memory is the reset state, because GamepadState is cleared with memset.
struct TouchpadMouse {
    static constexpr int MaxFingers = 2;

    // Distances are in touchpad widths. The pads report about 1920 x 1070
    // (DualSense) or 1920 x 940 (DualShock 4) evenly spaced points.
    static constexpr float HeightInWidths = 0.55f;
    // Part of the stream's width that a swipe across the whole pad covers
    static constexpr float PointerSpeed = 0.6f;
    // A swipe over the pad's height scrolls about 10 wheel clicks of 120 units
    static constexpr float ScrollUnitsPerWidth = 2200.0f;
    // A touch that moves further or lasts longer than this isn't a tap
    static constexpr float TapDistance = 0.015f;
    static constexpr uint32_t TapTimeMs = 250;
    static constexpr float ScrollAxisDistance = 0.01f;

    struct Output {
        int moveX, moveY;
        // Wheel units, positive for up and right. The content follows the fingers.
        int scrollX, scrollY;
        // The number of fingers in a finished tap, or 0
        int tapFingers;
    };

    int fingersDown() const { return fingers[0].down + fingers[1].down; }

    void fingerDown(int index, float x, float y, uint32_t timeMs)
    {
        if (index < 0 || index >= MaxFingers) return;
        if (fingersDown() == 0) {
            *this = {};
            startMs = timeMs;
            maybeTap = true;
        }
        fingers[index] = {true, x, y, x, y};
        if (fingersDown() == 2) multiFinger = true;
    }

    // clicking is true while the pad is pressed down as the left mouse button.
    // A second finger can then drag, so that one can hold and the other can move.
    Output fingerMove(int index, float x, float y, uint32_t timeMs, int streamWidth, bool clicking)
    {
        Output out = {};
        // Ignore a finger that was already resting on the pad when this started
        if (index < 0 || index >= MaxFingers || !fingers[index].down) return out;

        Finger& finger = fingers[index];
        const float dx = x - finger.x;
        const float dy = (y - finger.y) * HeightInWidths;
        finger.x = x;
        finger.y = y;

        if (maybeTap) {
            // Hold the pointer still during a tap, so that it clicks where it points
            maybeTap = timeMs - startMs <= TapTimeMs &&
                       std::hypot(x - finger.startX, (y - finger.startY) * HeightInWidths) <= TapDistance;
            if (maybeTap) return out;
        }

        if (clicking || !multiFinger) {
            out.moveX = takeWhole(moveX, dx * PointerSpeed * streamWidth);
            out.moveY = takeWhole(moveY, dy * PointerSpeed * streamWidth);
        }
        else if (fingersDown() == 2) {
            // Each finger adds half, so that two fingers scroll by their average
            scroll(dx / 2, dy / 2, out);
        }
        // Otherwise one finger is left over from a scroll. It would nudge the
        // pointer while it lifts, so it has to touch the pad again first.
        return out;
    }

    Output fingerUp(int index, uint32_t timeMs)
    {
        Output out = {};
        if (index < 0 || index >= MaxFingers || !fingers[index].down) return out;
        fingers[index].down = false;
        if (fingersDown() == 0 && maybeTap && timeMs - startMs <= TapTimeMs) {
            out.tapFingers = multiFinger ? 2 : 1;
        }
        return out;
    }

    // Pressing the pad down is a click of its own, not the start of a tap
    void cancelTap() { maybeTap = false; }

    struct Finger {
        bool down;
        float x, y;
        float startX, startY;
    };
    Finger fingers[MaxFingers];
    uint32_t startMs;
    bool maybeTap;
    bool multiFinger;
    enum Axis { Undecided, Horizontal, Vertical } scrollAxis;
    // Movement that hasn't been sent yet
    float moveX, moveY, scrollX, scrollY;

private:
    static int takeWhole(float& pending, float amount)
    {
        pending += amount;
        const int whole = (int)pending;
        pending -= whole;
        return whole;
    }

    void scroll(float dx, float dy, Output& out)
    {
        if (scrollAxis == Undecided) {
            // Follow only the main direction, because fingers never move quite straight
            scrollX += dx;
            scrollY += dy;
            if (std::fabs(scrollX) < ScrollAxisDistance && std::fabs(scrollY) < ScrollAxisDistance) return;
            scrollAxis = std::fabs(scrollX) > std::fabs(scrollY) ? Horizontal : Vertical;
            scrollX = scrollY = 0;
        }
        else if (scrollAxis == Horizontal) {
            out.scrollX = -takeWhole(scrollX, dx * ScrollUnitsPerWidth);
        }
        else {
            out.scrollY = takeWhole(scrollY, dy * ScrollUnitsPerWidth);
        }
    }
};
