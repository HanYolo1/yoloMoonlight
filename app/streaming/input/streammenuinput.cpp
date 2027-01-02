// Input for the stream menu. While it is open, everything that the user presses
// goes to the menu, and the host sees a neutral controller, keyboard and mouse.
#include "streaming/session.h"

#include <Limelight.h>
#include "SDL_compat.h"
#include "streaming/input/steamcontroller/steamcontrollerhost.h"

// How far to push the left stick to move in the menu, and how far it has to return
#define MENU_STICK_PRESS 20000
#define MENU_STICK_RELEASE 10000

using Overlay::MenuInput;

std::atomic<bool> SdlInputHandler::s_MenuOpen { false };

static const char* const KEYBOARD_HINT = "Tab: Switch page     Enter: Select     Esc: Close";
static const char* const STEAM_CONTROLLER_HINT = "L1/R1: Switch page     A: Select     B: Close";

void SdlInputHandler::setMenuOpen(bool open)
{
    if (s_MenuOpen == open) {
        return;
    }

    if (open) {
        raiseAllKeys();
        releaseMouseAndTouch();

        for (GamepadState& state : m_GamepadState) {
            if (state.controller == nullptr) {
                continue;
            }

            // Release everything that the host could see as held. This uses the
            // real state, so it must come before s_MenuOpen blocks it.
            LiSendMultiControllerEvent(state.index, m_GamepadMask, 0, 0, 0, 0, 0, 0, 0);
            releaseTouchpadMouse(&state);
            releaseGamepadMouseButtons(&state);
            state.mouseHotkeyHeld = false;
            state.menuStickDirection = 0;
#if SDL_VERSION_ATLEAST(2, 0, 14)
            if (!state.touchpadMouseActive) {
                liftTouchpadFingers(&state);
            }
            state.touchpadMouse = {};
            state.touchpadFingersIgnored = state.touchpadFingersDown;
            if (state.gyroReportPeriodMs) {
                // The game would keep turning with the last value
                LiSendControllerMotionEvent((uint8_t)state.index, LI_MOTION_TYPE_GYRO, 0, 0, 0);
            }
#endif
        }
        s_MenuOpen = true;
    }
    else {
        s_MenuOpen = false;

        // Buttons that are still held, such as the one that closed the menu,
        // stay hidden from the game until they are released.
        for (GamepadState& state : m_GamepadState) {
            if (state.controller != nullptr) {
                state.hiddenButtons |= state.heldButtons;
                updateSentButtons(&state);
            }
        }
        for (GamepadState& state : m_GamepadState) {
            if (state.controller != nullptr && state.mouseEmulationTimer == 0) {
                sendGamepadState(&state);
            }
        }
    }

#if HAVE_STEAM_CONTROLLER_DRIVER
    if (m_SteamHost != nullptr) {
        SteamControllerHost::setMenuOpen(open);
    }
#endif
}

void SdlInputHandler::releaseMouseAndTouch()
{
    for (auto it = m_MouseButtonsDown.constBegin(); it != m_MouseButtonsDown.constEnd(); ++it) {
        LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, it.value());
        m_MenuMouseButtons |= SDL_BUTTON(it.key());
    }
    m_MouseButtonsDown.clear();

    for (SDL_TouchFingerEvent event : std::as_const(m_FingersDown)) {
        if (m_AbsoluteTouchMode) {
            event.type = SDL_FINGERUP;
            handleAbsoluteFingerEvent(&event, true);
        }
        m_MenuFingers.insert(event.fingerId);
    }
    if (!m_AbsoluteTouchMode && !m_FingersDown.isEmpty()) {
        cancelRelativeTouch();
    }
    m_FingersDown.clear();
}

void SdlInputHandler::handleMenuKey(SDL_KeyboardEvent* event)
{
    if (event->state == SDL_RELEASED) {
        return;
    }

    auto* session = Session::get();
    switch (event->keysym.scancode) {
    case SDL_SCANCODE_UP:
        session->menuInput(MenuInput::Up, KEYBOARD_HINT);
        return;
    case SDL_SCANCODE_DOWN:
        session->menuInput(MenuInput::Down, KEYBOARD_HINT);
        return;
    default:
        break;
    }

    // Only moving up and down repeats while a key is held
    if (event->repeat) {
        return;
    }

    switch (event->keysym.scancode) {
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_PAGEUP:
        session->menuInput(MenuInput::PreviousTab, KEYBOARD_HINT);
        break;
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_PAGEDOWN:
        session->menuInput(MenuInput::NextTab, KEYBOARD_HINT);
        break;
    case SDL_SCANCODE_TAB:
        session->menuInput(event->keysym.mod & KMOD_SHIFT ? MenuInput::PreviousTab : MenuInput::NextTab, KEYBOARD_HINT);
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_SPACE:
        session->menuInput(MenuInput::Select, KEYBOARD_HINT);
        break;
    case SDL_SCANCODE_ESCAPE:
    case SDL_SCANCODE_AC_BACK:
        session->menuInput(MenuInput::Back, KEYBOARD_HINT);
        break;
    default:
        break;
    }
}

void SdlInputHandler::handleMenuButtons(int buttons, const char* hint)
{
    static const struct {
        int button;
        MenuInput input;
    } inputs[] = {
        { GamepadHotkeys::Up, MenuInput::Up },
        { GamepadHotkeys::Down, MenuInput::Down },
        { GamepadHotkeys::Left, MenuInput::PreviousTab },
        { GamepadHotkeys::Right, MenuInput::NextTab },
        { GamepadHotkeys::LeftShoulder, MenuInput::PreviousTab },
        { GamepadHotkeys::RightShoulder, MenuInput::NextTab },
        { GamepadHotkeys::A, MenuInput::Select },
        { GamepadHotkeys::B, MenuInput::Back },
    };
    for (const auto& entry : inputs) {
        // An earlier button can close the menu
        if ((buttons & entry.button) && s_MenuOpen) {
            Session::get()->menuInput(entry.input, hint);
        }
    }
}

void SdlInputHandler::handleMenuStick(GamepadState* state)
{
    const int direction = state->lsY > MENU_STICK_PRESS ? 1 : state->lsY < -MENU_STICK_PRESS ? -1 :
                          abs(state->lsY) < MENU_STICK_RELEASE ? 0 : state->menuStickDirection;
    if (direction != state->menuStickDirection) {
        state->menuStickDirection = direction;
        if (direction != 0) {
            handleMenuButtons(direction > 0 ? GamepadHotkeys::Up : GamepadHotkeys::Down, menuHint(state));
        }
    }
}

const char* SdlInputHandler::menuHint(GamepadState* state)
{
#if SDL_VERSION_ATLEAST(2, 0, 14)
    switch (moonlightControllerType(state->controller)) {
    case LI_CTYPE_PS:
        return m_SwapFaceButtons ? "L1/R1: Switch page     Circle: Select     Cross: Close" :
                                   "L1/R1: Switch page     Cross: Select     Circle: Close";
    case LI_CTYPE_NINTENDO:
        // SDL reports face buttons by position. Nintendo prints them mirrored.
        return m_SwapFaceButtons ? "L/R: Switch page     A: Select     B: Close" :
                                   "L/R: Switch page     B: Select     A: Close";
    default:
        break;
    }
#else
    Q_UNUSED(state);
#endif
    return m_SwapFaceButtons ? "LB/RB: Switch page     B: Select     A: Close" :
                               "LB/RB: Switch page     A: Select     B: Close";
}

const char* SdlInputHandler::currentMenuHint()
{
    for (GamepadState& state : m_GamepadState) {
        // The menu was opened from a controller if it is holding buttons
        if (state.controller != nullptr && state.heldButtons != 0) {
            return menuHint(&state);
        }
    }
#if HAVE_STEAM_CONTROLLER_DRIVER
    if (m_SteamHost != nullptr && SteamControllerHost::buttonsHeld()) {
        return STEAM_CONTROLLER_HINT;
    }
#endif
    return KEYBOARD_HINT;
}

void SdlInputHandler::handleSteamControllerMenuButtons(int buttons)
{
    handleMenuButtons(buttons, STEAM_CONTROLLER_HINT);
}
