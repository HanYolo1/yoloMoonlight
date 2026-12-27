#pragma once

// Controller button combinations that Moonlight handles itself while streaming.
// Shared by the preferences, the settings UI, the SDL input path and the direct
// Steam Controller path, so it must not depend on Qt, SDL or Limelight.
// gamepad.cpp asserts that the button values match the Limelight protocol flags.

namespace GamepadHotkeys {

enum Button {
    Up = 0x0001, Down = 0x0002, Left = 0x0004, Right = 0x0008,
    Start = 0x0010, Select = 0x0020,
    LeftStick = 0x0040, RightStick = 0x0080,
    LeftShoulder = 0x0100, RightShoulder = 0x0200,
    Guide = 0x0400,
    A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
    Paddle1 = 0x010000, Paddle2 = 0x020000, Paddle3 = 0x040000, Paddle4 = 0x080000,
    Touchpad = 0x100000, Misc = 0x200000
};

// Indexed by SDL_GameControllerButton.
constexpr int SdlButtonMap[] = {
    A, B, X, Y,
    Select, Guide, Start,
    LeftStick, RightStick,
    LeftShoulder, RightShoulder,
    Up, Down, Left, Right,
    Misc,
    Paddle1, Paddle2, Paddle3, Paddle4,
    Touchpad,
};
constexpr int SdlButtonCount = sizeof(SdlButtonMap) / sizeof(SdlButtonMap[0]);

constexpr int AllButtons = 0x3FF7FF;

enum Action {
    NoAction = -1,
    Disconnect,
    ToggleStats,
    ToggleTimingGraph,
    // Held and then released, unlike the others, which act on the press.
    ToggleMouse,
    // Switches a PlayStation touchpad between the game and the host's mouse.
    ToggleTouchpad,
    ToggleMenu,
    TakeScreenshot,
    ActionCount
};

// The buttons for each action. 0 means that the action has no hotkey.
struct Bindings {
    int buttons[ActionCount] = {
        Start | Select | LeftShoulder | RightShoulder,
        Select | LeftShoulder | RightShoulder | X,
        Select | LeftShoulder | RightShoulder | Y,
        Start,
        Select | Touchpad,
        Select | LeftShoulder | RightShoulder | A,
        Select | LeftShoulder | RightShoulder | B,
    };
};

constexpr bool isHold(int action) { return action == ToggleMouse; }

inline int buttonCount(int buttons)
{
    int count = 0;
    for (; buttons != 0; buttons &= buttons - 1) ++count;
    return count;
}

// A press hotkey takes its last button away from the game, so it needs two or more.
inline bool isUsable(int action, int buttons)
{
    return buttons != 0 && (buttons & ~AllButtons) == 0 &&
           (isHold(action) || buttonCount(buttons) >= 2);
}

// Returns the press action for exactly these buttons.
inline int pressedAction(const Bindings& bindings, int buttons)
{
    for (int action = 0; action < ActionCount; ++action) {
        if (!isHold(action) && bindings.buttons[action] != 0 && bindings.buttons[action] == buttons) {
            return action;
        }
    }
    return NoAction;
}

// True if these buttons look like the start of a press hotkey, so that mouse control
// doesn't click with the rest of it. Buttons that mouse control uses itself don't count
// on their own: only another one, such as Select, shows that a hotkey is meant.
inline bool startsHotkey(const Bindings& bindings, int buttons)
{
    constexpr int mouseControl = A | B | X | LeftShoulder | RightShoulder | Up | Down | Left | Right;
    if ((buttons & ~mouseControl) == 0) return false;
    for (int action = 0; action < ActionCount; ++action) {
        if (!isHold(action) && (bindings.buttons[action] & buttons) == buttons) return true;
    }
    return false;
}

// Returns the other action that would get in the way of these buttons, or NoAction.
// Buttons go down one at a time, so a press hotkey contained in a larger
// combination would always run first. A hold hotkey inside a larger press
// hotkey is fine, because the press cancels the hold.
inline int conflictingAction(const Bindings& bindings, int action, int buttons)
{
    for (int other = 0; other < ActionCount; ++other) {
        const int existing = bindings.buttons[other];
        if (other == action || existing == 0) continue;
        const int shared = existing & buttons;
        if ((shared == existing && !isHold(other)) || (shared == buttons && !isHold(action)) ||
            existing == buttons) {
            return other;
        }
    }
    return NoAction;
}

// What each controller button sends to games, indexed by SDL_GameControllerButton.
// Hotkeys, mouse control and the menus keep using the real buttons, so a changed
// button can never lock someone out of them.
constexpr int SendDefault = 0;
constexpr int SendNothing = -1;
// Only buttons that every controller type has on the host can be sent.
constexpr int SendTargetCount = 15;

struct ButtonMapping {
    int sent[SdlButtonCount] = {};
};

constexpr int swappedSdlButton(int button)
{
    // A <-> B and X <-> Y
    return button < 4 ? button ^ 1 : button;
}

inline bool isSendTarget(int value)
{
    if (value == SendDefault || value == SendNothing) return true;
    for (int i = 0; i < SendTargetCount; ++i) {
        if (SdlButtonMap[i] == value) return true;
    }
    return false;
}

// Returns the flag that each button sends. The result is indexed by the button
// after the face button swap, which is how the input code tracks held buttons.
inline ButtonMapping resolveMapping(const ButtonMapping& mapping, bool swapFaceButtons)
{
    ButtonMapping resolved;
    for (int i = 0; i < SdlButtonCount; ++i) {
        const int button = swapFaceButtons ? swappedSdlButton(i) : i;
        resolved.sent[button] = mapping.sent[i] == SendDefault ? SdlButtonMap[button] :
                                mapping.sent[i] == SendNothing ? 0 : mapping.sent[i];
    }
    return resolved;
}

// Flags that are not SDL buttons, such as grip touches, pass through unchanged.
inline int mapButtons(const ButtonMapping& resolved, int buttons)
{
    int sent = buttons & ~AllButtons;
    for (int i = 0; i < SdlButtonCount; ++i) {
        if (buttons & SdlButtonMap[i]) sent |= resolved.sent[i];
    }
    return sent;
}

} // namespace GamepadHotkeys
