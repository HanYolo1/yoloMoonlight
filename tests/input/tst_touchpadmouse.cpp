#include "../../app/streaming/input/touchpadmouse.h"

#include <cstdio>
#include <cstdlib>

static const int StreamWidth = 3840;

static void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static bool nothing(const TouchpadMouse::Output& out)
{
    return !out.moveX && !out.moveY && !out.scrollX && !out.scrollY && !out.tapFingers;
}

static void add(TouchpadMouse::Output& total, const TouchpadMouse::Output& out)
{
    total.moveX += out.moveX;
    total.moveY += out.moveY;
    total.scrollX += out.scrollX;
    total.scrollY += out.scrollY;
}

int main()
{
    {
        TouchpadMouse pad = {};
        pad.fingerDown(0, 0.1f, 0.5f, 1000);
        TouchpadMouse::Output total = {};
        for (int i = 1; i <= 800; ++i) add(total, pad.fingerMove(0, 0.1f + i * 0.001f, 0.5f, 1000 + i, StreamWidth, false));
        // 0.8 pad widths, less the start that could still have been a tap
        require(total.moveX > 1780 && total.moveX <= 1844 && total.moveY == 0, "one finger moves the pointer");
        require(total.scrollX == 0 && total.scrollY == 0, "one finger doesn't scroll");
        require(nothing(pad.fingerUp(0, 1801)), "a swipe isn't a tap");
    }
    {
        // Steps smaller than a pixel must add up
        TouchpadMouse pad = {};
        pad.fingerDown(0, 0.5f, 0.5f, 0);
        pad.fingerMove(0, 0.5f, 0.5f, 300, StreamWidth, false);
        int moved = 0;
        for (int i = 1; i <= 100; ++i) moved += pad.fingerMove(0, 0.5f, 0.5f - i * 0.0005f, 300 + i, StreamWidth, false).moveY;
        require(moved <= -62 && moved >= -64, "slow movement isn't lost");
    }
    {
        TouchpadMouse pad = {};
        pad.fingerDown(0, 0.5f, 0.5f, 0xFFFFFFF0u);
        require(nothing(pad.fingerMove(0, 0.505f, 0.5f, 20, StreamWidth, false)), "a tap doesn't move the pointer");
        require(pad.fingerUp(0, 60).tapFingers == 1, "tap, also while the clock wraps");
        pad.fingerDown(0, 0.5f, 0.5f, 1000);
        require(pad.fingerUp(0, 1400).tapFingers == 0, "a long touch isn't a tap");
        pad.fingerDown(0, 0.5f, 0.5f, 2000);
        pad.cancelTap();
        require(pad.fingerUp(0, 2050).tapFingers == 0, "a click isn't also a tap");
        pad.fingerDown(0, 0.4f, 0.5f, 3000);
        pad.fingerDown(1, 0.6f, 0.5f, 3010);
        require(pad.fingerUp(1, 3080).tapFingers == 0, "the tap ends with the last finger");
        require(pad.fingerUp(0, 3090).tapFingers == 2, "two finger tap");
    }
    {
        TouchpadMouse pad = {};
        pad.fingerDown(0, 0.4f, 0.2f, 0);
        pad.fingerDown(1, 0.6f, 0.2f, 5);
        TouchpadMouse::Output total = {};
        for (int i = 1; i <= 100; ++i) {
            add(total, pad.fingerMove(0, 0.4f + i * 0.0002f, 0.2f + i * 0.005f, 5 + i, StreamWidth, false));
            add(total, pad.fingerMove(1, 0.6f + i * 0.0002f, 0.2f + i * 0.005f, 5 + i, StreamWidth, false));
        }
        require(total.scrollY > 500 && total.scrollY <= 605, "fingers down scroll up");
        require(total.scrollX == 0, "a vertical scroll stays vertical");
        require(total.moveX == 0 && total.moveY == 0, "a scroll doesn't move the pointer");
        pad.fingerUp(1, 200);
        require(nothing(pad.fingerMove(0, 0.9f, 0.9f, 210, StreamWidth, false)), "the last finger of a scroll is ignored");
        require(nothing(pad.fingerUp(0, 220)), "a scroll isn't a tap");
        pad.fingerDown(0, 0.5f, 0.5f, 1000);
        require(pad.fingerMove(0, 0.6f, 0.5f, 1010, StreamWidth, false).moveX > 0, "a new touch moves the pointer again");
    }
    {
        TouchpadMouse pad = {};
        pad.fingerDown(0, 0.3f, 0.9f, 0);
        pad.cancelTap();
        pad.fingerDown(1, 0.5f, 0.5f, 500);
        const auto out = pad.fingerMove(1, 0.6f, 0.5f, 510, StreamWidth, true);
        require(out.moveX > 0 && out.scrollX == 0, "a second finger drags while the pad is pressed");
    }
    {
        TouchpadMouse pad = {};
        require(nothing(pad.fingerMove(0, 0.9f, 0.9f, 0, StreamWidth, false)), "a finger that never went down is ignored");
        require(nothing(pad.fingerUp(0, 1)), "its release is ignored");
        pad.fingerDown(2, 0.5f, 0.5f, 10);
        require(pad.fingersDown() == 0 && nothing(pad.fingerUp(2, 20)), "extra fingers are ignored");
    }
    return 0;
}
