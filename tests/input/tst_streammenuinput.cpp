// What the host and the stream menu get from keys, mouse, touch and controllers
// around opening and closing the menu. Uses SDL's dummy video driver and a virtual
// controller, so it needs no display or devices.
#include "streaming/session.h"
#include "settings/mappingmanager.h"
#include "utils.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using Overlay::MenuInput;

static std::vector<std::string> g_Host;
static std::vector<MenuInput> g_Menu;
static std::string g_OpenHint;
static int g_MenuUpdates;
static bool g_Open;
static uint32_t g_HostFeatures;
static SdlInputHandler* g_Input;

static void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        for (const auto& line : g_Host) std::fprintf(stderr, "  host: %s\n", line.c_str());
        for (MenuInput input : g_Menu) std::fprintf(stderr, "  menu: %d\n", int(input));
        std::exit(1);
    }
}

static int sent(const char* format, int a, int b = 0)
{
    char line[64];
    std::snprintf(line, sizeof(line), format, a, b);
    g_Host.push_back(line);
    return 0;
}

// ----- the host connection -----
extern "C" {
int LiSendMouseButtonEvent(char action, int button) { return sent(action == BUTTON_ACTION_PRESS ? "mouse down %d" : "mouse up %d", button); }
int LiSendKeyboardEvent(short key, char action, char) { return sent(action == KEY_ACTION_DOWN ? "key down %x" : "key up %x", key & 0xff); }
int LiSendKeyboardEvent2(short key, char action, char, char) { return sent(action == KEY_ACTION_DOWN ? "key down %x" : "key up %x", key & 0xff); }
int LiSendMultiControllerEvent(uint8_t, uint16_t, int buttons, unsigned char, unsigned char, short, short, short, short) { return sent("pad %x", buttons); }
int LiSendTouchEvent(uint8_t type, uint32_t id, float, float, float, float, float, uint16_t) { return sent("touch %d finger %d", type, id); }
int LiSendMouseMoveEvent(short, short) { return 0; }
int LiSendMousePositionEvent(short, short, short, short) { return 0; }
int LiSendPenEvent(uint8_t, uint8_t, uint8_t, float, float, float, float, float, uint16_t, uint8_t) { return 0; }
int LiSendScrollEvent(signed char) { return 0; }
int LiSendHScrollEvent(signed char) { return 0; }
int LiSendHighResScrollEvent(short) { return 0; }
int LiSendHighResHScrollEvent(short) { return 0; }
int LiSendUtf8TextEvent(const char*, unsigned int) { return 0; }
int LiSendControllerBatteryEvent(uint8_t, uint8_t, uint8_t) { return 0; }
int LiSendControllerMotionEvent(uint8_t, uint8_t, float, float, float) { return 0; }
int LiSendControllerTouchEvent2(uint8_t, uint8_t, uint8_t, uint32_t, float, float, float) { return 0; }
int LiSendControllerArrivalEvent(uint8_t, uint16_t, uint8_t, uint32_t, uint16_t) { return 0; }
int LiSendControllerSpeakerArrivalEvent(uint8_t, uint16_t, uint8_t, uint32_t, uint16_t, uint64_t) { return 0; }
int LiSendSteamControllerAttributesEvent(uint8_t, const LI_STEAM_CONTROLLER_ATTRIBUTES*) { return 0; }
uint32_t LiGetHostFeatureFlags(void) { return g_HostFeatures; }
}

// ----- the touchscreen, which replaces these SDL functions for the input code -----
static SDL_Finger g_Finger;
static bool g_FingerDown;
extern "C" {
SDL_TouchDeviceType SDL_GetTouchDeviceType(SDL_TouchID) { return SDL_TOUCH_DEVICE_DIRECT; }
int SDL_GetNumTouchFingers(SDL_TouchID) { return g_FingerDown ? 1 : 0; }
SDL_Finger* SDL_GetTouchFinger(SDL_TouchID, int) { return &g_Finger; }
}

// ----- the session -----
alignas(Session) static char g_SessionStorage[sizeof(Session)];
Session* Session::s_ActiveSession = reinterpret_cast<Session*>(g_SessionStorage);

void Session::toggleMenu()
{
    g_Open = !g_Open;
    if (g_Open) g_OpenHint = g_Input->currentMenuHint();
    g_Input->setMenuOpen(g_Open);
}
void Session::menuInput(MenuInput input, const char*) { g_Menu.push_back(input); }
void Session::updateMenu() { ++g_MenuUpdates; }
void Session::takeScreenshot() {}
void Session::toggleFullscreen() {}
void Session::setShouldExit(bool) {}
void Session::notifyMouseEmulationMode(bool) {}
bool Overlay::OverlayManager::isStatsEnabled() { return false; }
bool Overlay::OverlayManager::isTimingGraphEnabled() { return false; }
void Overlay::OverlayManager::setOverlayState(OverlayType, bool) {}
void Overlay::OverlayManager::setTimingGraphState(bool) {}
void Overlay::OverlayManager::setStatusMessage(StatusSource, const std::string&) {}
QAtomicInt g_AsyncLoggingEnabled;

MappingManager::MappingManager() {}
void MappingManager::applyMappings() {}
bool WMUtils::isRunningDesktopEnvironment() { return true; }
GamepadHotkeys::Bindings StreamingPreferences::gamepadHotkeyBindings() const { return {}; }

static bool nothing() { return g_Host.empty() && g_Menu.empty(); }
static void clear() { g_Host.clear(); g_Menu.clear(); }
static int countHost(const std::string& line)
{
    int count = 0;
    for (const auto& entry : g_Host) count += entry == line;
    return count;
}

static void key(SDL_Scancode code, bool down, int mod = 0)
{
    SDL_KeyboardEvent event = {};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.keysym.scancode = code;
    event.keysym.sym = SDL_GetKeyFromScancode(code);
    event.keysym.mod = Uint16(mod);
    g_Input->handleKeyEvent(&event);
}

static void mouse(int button, bool down)
{
    SDL_MouseButtonEvent event = {};
    event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    event.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.button = Uint8(button);
    event.x = event.y = 100;
    g_Input->handleMouseButtonEvent(&event);
}

static void finger(Uint32 type, SDL_FingerID id)
{
    SDL_TouchFingerEvent event = {};
    g_Finger.id = id;
    g_FingerDown = type != SDL_FINGERUP;
    event.type = type;
    event.timestamp = SDL_GetTicks();
    event.fingerId = id;
    event.x = event.y = 0.5f;
    g_Input->handleTouchFingerEvent(&event);
}

static SDL_JoystickID g_Pad;
static void pad(SDL_GameControllerButton button, bool down)
{
    SDL_ControllerButtonEvent event = {};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.which = g_Pad;
    event.button = Uint8(button);
    g_Input->handleControllerButtonEvent(&event);
}

static void toggleMenu()
{
    Session::get()->toggleMenu();
}

constexpr int COMBO = KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT;

static void testKeys()
{
    key(SDL_SCANCODE_LCTRL, true, KMOD_LCTRL);
    key(SDL_SCANCODE_W, true, KMOD_LCTRL);
    clear();
    toggleMenu();
    require(countHost("key up 57") == 1 && g_Host.size() == 2, "opening the menu releases held keys");
    clear();
    key(SDL_SCANCODE_W, false);
    require(nothing(), "the host doesn't see that key's release again");
    key(SDL_SCANCODE_DOWN, true);
    require(g_Menu.size() == 1 && g_Menu[0] == MenuInput::Down, "keys move the menu");
    toggleMenu();
    clear();
    key(SDL_SCANCODE_DOWN, false);
    key(SDL_SCANCODE_LCTRL, false);
    require(nothing(), "keys from before the menu closed release silently");
    key(SDL_SCANCODE_DOWN, true);
    key(SDL_SCANCODE_DOWN, false);
    require(g_Host.size() == 2, "a new press and its release reach the host");

    // Open and close with the shortcut
    for (int i = 0; i < 2; ++i) {
        clear();
        key(SDL_SCANCODE_O, true, COMBO);
        key(SDL_SCANCODE_O, false, COMBO);
        require(g_Open == (i == 0) && nothing(), "the host sees nothing of the menu shortcut");
    }
    clear();

    toggleMenu();
    for (SDL_Scancode code : { SDL_SCANCODE_S, SDL_SCANCODE_F, SDL_SCANCODE_M }) {
        g_MenuUpdates = 0;
        key(code, true, COMBO);
        require(g_MenuUpdates == 1, "shortcuts update the open menu");
        key(code, false, COMBO);
    }
    key(SDL_SCANCODE_M, true, COMBO);
    toggleMenu();
    clear();
}

static void testMouse()
{
    g_Input->setCaptureActive(true);
    mouse(SDL_BUTTON_LEFT, true);
    require(countHost("mouse down 1") == 1, "a click reaches the host");
    clear();
    toggleMenu();
    require(countHost("mouse up 1") == 1, "opening the menu releases the mouse button");
    clear();
    mouse(SDL_BUTTON_LEFT, false);
    require(nothing(), "its real release is not sent again");

    mouse(SDL_BUTTON_LEFT, true);
    toggleMenu();
    clear();
    mouse(SDL_BUTTON_LEFT, false);
    require(nothing(), "a click in the menu doesn't reach the host");
    // The release of a click in the menu can get lost
    toggleMenu();
    mouse(SDL_BUTTON_RIGHT, true);
    toggleMenu();
    clear();
    mouse(SDL_BUTTON_RIGHT, true);
    mouse(SDL_BUTTON_RIGHT, false);
    require(countHost("mouse down 3") == 1 && countHost("mouse up 3") == 1, "the next click is complete");

    for (bool captured : { true, false }) {
        g_Input->setCaptureActive(captured);
        toggleMenu();
        const bool absolute = g_Input->isAbsoluteMouseMode();
        g_Input->toggleMouseMode();
        require(g_Input->isAbsoluteMouseMode() != absolute, "the menu changes the mouse mode");
        require(g_Input->isCaptureActive() == captured, "changing it in the menu keeps the capture state");
        toggleMenu();
    }
    g_Input->toggleMouseMode();
    require(g_Input->isCaptureActive(), "the shortcut outside the menu captures the mouse");
    clear();
}

static void testTouch(bool absolute)
{
    if (absolute) {
        g_HostFeatures = LI_FF_PEN_TOUCH_EVENTS;
        finger(SDL_FINGERDOWN, 7);
        require(countHost("touch 1 finger 7") == 1, "a touch reaches the host");
        clear();
        toggleMenu();
        require(countHost("touch 4 finger 7") == 1, "opening the menu cancels the touch");
        clear();
        finger(SDL_FINGERMOTION, 7);
        finger(SDL_FINGERUP, 7);
        toggleMenu();
        require(countHost("touch 2 finger 7") == 0 && countHost("touch 3 finger 7") == 0, "the cancelled touch stays away");
        g_HostFeatures = 0;
        clear();
    }

    finger(SDL_FINGERDOWN, 7);
    clear();
    toggleMenu();
    require(countHost("mouse down 1") == 0, "opening the menu doesn't click");
    if (absolute) require(countHost("mouse up 1") == 1, "opening the menu releases the emulated click");
    clear();
    finger(SDL_FINGERUP, 7);
    toggleMenu();
    SDL_Delay(750);
    require(countHost("mouse down 1") == 0 && countHost("mouse down 3") == 0,
            "a finger from before the menu doesn't tap, drag or long press");
    clear();
}

static void testController()
{
    pad(SDL_CONTROLLER_BUTTON_BACK, true);
    pad(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, true);
    pad(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
    pad(SDL_CONTROLLER_BUTTON_A, true);
    require(g_Open && g_OpenHint.find("LB/RB") == 0, "the hotkey opens the menu with the controller's buttons shown");
    for (auto button : { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_BACK }) {
        pad(button, false);
    }
    clear();

    // The stats hotkey, with every order that has Select first
    pad(SDL_CONTROLLER_BUTTON_BACK, true);
    pad(SDL_CONTROLLER_BUTTON_A, true);
    pad(SDL_CONTROLLER_BUTTON_A, false);
    pad(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, true);
    pad(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
    require(nothing(), "the start of a hotkey doesn't use the menu");
    g_MenuUpdates = 0;
    pad(SDL_CONTROLLER_BUTTON_X, true);
    require(nothing() && g_MenuUpdates == 1, "a hotkey in the menu updates it");
    for (auto button : { SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_BACK }) {
        pad(button, false);
    }
    require(nothing(), "releasing it does nothing");

    pad(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
    pad(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, false);
    pad(SDL_CONTROLLER_BUTTON_A, true);
    pad(SDL_CONTROLLER_BUTTON_A, false);
    require(g_Menu == std::vector<MenuInput>{ MenuInput::NextTab, MenuInput::Select }, "single buttons use the menu");
    toggleMenu();
    clear();
}

int main()
{
    SDL_SetMainReady();
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    require(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) == 0, SDL_GetError());
    SDL_Window* window = SDL_CreateWindow("test", 0, 0, 1280, 720, 0);
    require(window != nullptr, SDL_GetError());

    for (bool absoluteTouch : { true, false }) {
        alignas(StreamingPreferences) static char storage[sizeof(StreamingPreferences)];
        auto& prefs = *reinterpret_cast<StreamingPreferences*>(storage);
        prefs.absoluteTouchMode = absoluteTouch;
        prefs.multiController = true;
        SdlInputHandler input(prefs, 1280, 720);
        g_Input = &input;
        input.setWindow(window);
        input.initializeControllers();

        testKeys();
        testMouse();
        testTouch(absoluteTouch);

        if (!absoluteTouch) {
            const int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
            require(device >= 0, SDL_GetError());
            g_Pad = SDL_JoystickGetDeviceInstanceID(device);
            SDL_ControllerDeviceEvent added = {};
            added.type = SDL_CONTROLLERDEVICEADDED;
            added.which = device;
            input.handleControllerDeviceEvent(&added);
            testController();
        }
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("All stream menu input tests passed");
    return 0;
}
