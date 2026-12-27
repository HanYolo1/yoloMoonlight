#include "../../app/streaming/input/gamepadhotkeys.h"

#include <cstdio>
#include <cstdlib>

using namespace GamepadHotkeys;

static void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

int main()
{
    const Bindings defaults;
    const int shoulders = Select | LeftShoulder | RightShoulder;

    int allButtons = 0;
    for (int button : SdlButtonMap) allButtons |= button;
    require(allButtons == AllButtons, "AllButtons must cover the SDL button map");

    require(pressedAction(defaults, shoulders | Start) == Disconnect, "default disconnect hotkey");
    require(pressedAction(defaults, shoulders | X) == ToggleStats, "default stats hotkey");
    require(pressedAction(defaults, shoulders | Y) == ToggleTimingGraph, "default timing graph hotkey");
    require(pressedAction(defaults, Select | Touchpad) == ToggleTouchpad, "default touchpad hotkey");
    require(pressedAction(defaults, shoulders | A) == ToggleMenu, "default menu hotkey");
    require(pressedAction(defaults, shoulders | B) == TakeScreenshot, "default screenshot hotkey");
    require(pressedAction(defaults, shoulders) == NoAction, "partial combination");
    require(pressedAction(defaults, shoulders | X | A) == NoAction, "extra button");
    require(pressedAction(defaults, Start) == NoAction, "hold hotkeys never act on the press");
    require(pressedAction(defaults, 0) == NoAction, "no buttons");
    for (int action = 0; action < ActionCount; ++action) {
        require(isUsable(action, defaults.buttons[action]), "defaults are usable");
        require(conflictingAction(defaults, action, defaults.buttons[action]) == NoAction, "defaults don't clash");
    }

    require(startsHotkey(defaults, Select | LeftShoulder) && startsHotkey(defaults, shoulders), "part of a hotkey");
    require(!startsHotkey(defaults, LeftShoulder) && !startsHotkey(defaults, LeftShoulder | RightShoulder),
            "mouse control can use its own buttons");
    require(!startsHotkey(defaults, Select | B | Up) && !startsHotkey(defaults, Guide | A), "not part of a hotkey");
    require(!startsHotkey(defaults, 0), "no buttons start no hotkey");

    Bindings off = defaults;
    off.buttons[ToggleStats] = 0;
    require(pressedAction(off, 0) == NoAction, "a hotkey that is off never fires");
    require(conflictingAction(off, Disconnect, shoulders | X) == NoAction, "a hotkey that is off never clashes");

    require(!isUsable(ToggleStats, 0) && !isUsable(ToggleStats, A), "press hotkeys need two buttons");
    require(isUsable(ToggleStats, A | B) && isUsable(ToggleMouse, Guide), "usable hotkeys");
    require(!isUsable(ToggleStats, A | B | 0x400000), "unknown buttons");

    require(conflictingAction(defaults, Disconnect, shoulders | X) == ToggleStats, "same buttons");
    require(conflictingAction(defaults, ToggleStats, shoulders) == Disconnect, "part of another hotkey");
    require(conflictingAction(defaults, ToggleStats, shoulders | Start | A) == Disconnect, "contains another hotkey");
    require(conflictingAction(defaults, ToggleStats, Start | A) == NoAction, "a press may contain the hold");
    require(conflictingAction(defaults, ToggleMouse, Select | LeftShoulder) == NoAction, "the hold may be part of a press");
    require(conflictingAction(defaults, ToggleMouse, shoulders | X | A) == ToggleStats, "the hold can't contain a press");

    ButtonMapping mapping;
    const int all = AllButtons | 0x400000;
    require(mapButtons(resolveMapping(mapping, false), all) == all, "defaults pass everything through");
    // The input code has already swapped the face buttons when it maps them.
    require(mapButtons(resolveMapping(mapping, true), A | Start) == (A | Start), "defaults with the swap");
    mapping.sent[0] = X;           // the real A button
    mapping.sent[9] = SendNothing; // the left shoulder
    mapping.sent[16] = X;          // a paddle
    const ButtonMapping plain = resolveMapping(mapping, false);
    require(mapButtons(plain, A | LeftShoulder | Up) == (X | Up), "changed and disabled buttons");
    require(mapButtons(plain, A | Paddle1) == X && mapButtons(plain, Paddle1) == X, "two buttons can send the same");
    require(mapButtons(resolveMapping(mapping, true), B) == X, "the real A button arrives as B after the swap");
    require(mapButtons(resolveMapping(mapping, true), A) == A, "the real B button keeps its swapped default");
    require(isSendTarget(A) && isSendTarget(SendNothing) && !isSendTarget(Paddle1) && !isSendTarget(A | B), "send targets");
    return 0;
}
