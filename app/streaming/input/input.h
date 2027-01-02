#pragma once

#include "settings/streamingpreferences.h"
#include "backend/computermanager.h"

#include "SDL_compat.h"
#include "dualsensetriggers.h"
#include "gamepadhotkeys.h"
#include "touchpadmouse.h"
#include "steamcontroller/steamcontrollersdl.h"

#include <atomic>
#include <memory>

class SteamControllerHost;
class SteamControllerLink;


struct GamepadState {
    SDL_GameController* controller;
    bool hapticsAttached;
    bool speakerPcmAttached;
    SDL_JoystickID jsId;
    short index;
    // Owned by the Steam Controller (2026) driver, not SDL: controller stays null and the SDL
    // loops skip it; the slot only reserves the player index and the gamepad mask bit.
    bool steamOwned;

#if !SDL_VERSION_ATLEAST(2, 0, 9)
    SDL_Haptic* haptic;
    int hapticMethod;
    int hapticEffectId;
#endif

    SDL_TimerID mouseEmulationTimer;
    bool mouseHotkeyHeld;
    uint32_t mouseHotkeyDownTime;
    // Gamepad buttons that are holding down a mouse button on the host
    int mouseButtonsDown;

    // The touchpad moves the host's mouse instead of going to the game
    bool touchpadMouseActive;
    TouchpadMouse touchpadMouse;
    // The mouse button that pressing the touchpad is holding down on the host, or 0
    int touchpadMouseButton;
    // Touching fingers, and those that stay ignored until they lift because they
    // were already down when touchpadMouseActive changed. One bit per finger.
    uint32_t touchpadFingersDown, touchpadFingersIgnored;
    // Held buttons that the host must not see
    int hiddenButtons;

    bool clickpadButtonEmulationEnabled;
    bool emulatedClickpadButtonDown;

#if SDL_VERSION_ATLEAST(2, 0, 14)
    uint16_t gyroReportPeriodMs;
    float lastGyroEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastGyroEventTime;

    uint16_t accelReportPeriodMs;
    float lastAccelEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastAccelEventTime;
#endif

    // The direction that the left stick last moved in the stream menu: -1, 0 or 1
    int menuStickDirection;

    int buttons;     // Sent to the host
    int heldButtons; // Before button mapping, for hotkeys and mouse control
    short lsX, lsY;
    short rsX, rsY;
    unsigned char lt, rt;
};


// activeGamepadMask is a short, so we're bounded by the number of mask bits
#define MAX_GAMEPADS 16

#define MAX_FINGERS 2

#define GAMEPAD_HAPTIC_METHOD_NONE 0
#define GAMEPAD_HAPTIC_METHOD_LEFTRIGHT 1
#define GAMEPAD_HAPTIC_METHOD_SIMPLERUMBLE 2

#define GAMEPAD_HAPTIC_SIMPLE_HIFREQ_MOTOR_WEIGHT 0.33
#define GAMEPAD_HAPTIC_SIMPLE_LOWFREQ_MOTOR_WEIGHT 0.8

class SdlInputHandler
{
public:
    explicit SdlInputHandler(StreamingPreferences& prefs, int streamWidth, int streamHeight);

    ~SdlInputHandler();

    void setWindow(SDL_Window* window);

    void handleKeyEvent(SDL_KeyboardEvent* event);

    void handleMouseButtonEvent(SDL_MouseButtonEvent* event);

    void handleMouseMotionEvent(SDL_MouseMotionEvent* event);

    void handleMouseWheelEvent(SDL_MouseWheelEvent* event);

    void handleControllerAxisEvent(SDL_ControllerAxisEvent* event);

    void handleControllerButtonEvent(SDL_ControllerButtonEvent* event);

    void performGamepadHotkey(int action);

    void initializeControllers();

    void handleControllerDeviceEvent(SDL_ControllerDeviceEvent* event);

#if SDL_VERSION_ATLEAST(2, 0, 14)
    void handleControllerSensorEvent(SDL_ControllerSensorEvent* event);

    void handleControllerTouchpadEvent(SDL_ControllerTouchpadEvent* event);
#endif

#if SDL_VERSION_ATLEAST(2, 24, 0)
    void handleJoystickBatteryEvent(SDL_JoyBatteryEvent* event);
#endif

    void handleJoystickArrivalEvent(SDL_JoyDeviceEvent* event);

    // SDL_CODE_STEAM_CONTROLLER_LINK: a Steam Controller (2026) link came or went (main thread).
    void handleSteamControllerEvent(SDL_UserEvent* event);

    void sendText(QString& string);

    void rumble(uint16_t controllerNumber, uint16_t lowFreqMotor, uint16_t highFreqMotor);

    void rumbleTriggers(uint16_t controllerNumber, uint16_t leftTrigger, uint16_t rightTrigger);

    void setMotionEventState(uint16_t controllerNumber, uint8_t motionType, uint16_t reportRateHz);

    void setControllerLED(uint16_t controllerNumber, uint8_t r, uint8_t g, uint8_t b);

    void setAdaptiveTriggers(uint16_t controllerNumber, DualSenseOutputReport *report);



    void handleTouchFingerEvent(SDL_TouchFingerEvent* event);

    int getAttachedGamepadMask();

    int getAttachedPlayStationGamepadMask();

    void raiseAllKeys();

    // While the stream menu is open, input controls it and the host sees nothing pressed.
    void setMenuOpen(bool open);

    void toggleMouseMode();

    // Names the buttons of the controller in use, or the keys
    const char* currentMenuHint();

    bool isAbsoluteMouseMode() const { return m_AbsoluteMouseMode; }

    // SDL_CODE_STEAM_CONTROLLER_MENU: buttons pressed on a Steam Controller (2026) while the menu is open.
    void handleSteamControllerMenuButtons(int buttons);

    void notifyMouseLeave();

    void notifyFocusLost();

    void notifyFocusGained();

    bool isCaptureActive();

    bool isSystemKeyCaptureActive();

    void setCaptureActive(bool active);

    bool isMouseInVideoRegion(int mouseX, int mouseY, int windowWidth = -1, int windowHeight = -1);

    void updateKeyboardGrabState();

    void updatePointerRegionLock();

    static
    QString getUnmappedGamepads();

private:
    enum KeyCombo {
        KeyComboQuit,
        KeyComboUngrabInput,
        KeyComboToggleFullScreen,
        KeyComboToggleStatsOverlay,
        KeyComboToggleMouseMode,
        KeyComboToggleCursorHide,
        KeyComboToggleMinimize,
        KeyComboPasteText,
        KeyComboTogglePointerRegionLock,
        KeyComboQuitAndExit,
        KeyComboToggleKeyboardGrab,
        KeyComboToggleTimingGraph,
        KeyComboToggleMenu,
        KeyComboScreenshot,
        KeyComboMax
    };

    GamepadState*
    findStateForGamepad(SDL_JoystickID id);

    uint8_t moonlightControllerType(SDL_GameController* controller);

    void sendControllerArrival(GamepadState* state);

    void sendGamepadState(GamepadState* state);

    void toggleMouseEmulation(GamepadState* state);

    bool hasMouseTouchpad(GamepadState* state);

    void toggleTouchpadMouse(GamepadState* state);

    void pressTouchpadMouse(GamepadState* state);

    void releaseTouchpadMouse(GamepadState* state);

    void updateSentButtons(GamepadState* state);

    void sendGamepadBatteryState(GamepadState* state, SDL_JoystickPowerLevel level);

    void updateSteamGamepadMask();

#if HAVE_STEAM_CONTROLLER_DRIVER
    void steamControllerConnected(const std::shared_ptr<SteamControllerLink>& link, int generation);

    void steamControllerDisconnected(int linkId, int generation);
#endif

    void handleAbsoluteFingerEvent(SDL_TouchFingerEvent* event, bool cancel = false);

    void emulateAbsoluteFingerEvent(SDL_TouchFingerEvent* event);

    void disableTouchFeedback();

    void handleRelativeFingerEvent(SDL_TouchFingerEvent* event);

    void cancelRelativeTouch();

    void performSpecialKeyCombo(KeyCombo combo);

    void handleMenuKey(SDL_KeyboardEvent* event);

    void handleMenuButtons(int buttons, const char* hint);

    void handleMenuStick(GamepadState* state);

    const char* menuHint(GamepadState* state);

    void releaseGamepadMouseButtons(GamepadState* state);

    void liftTouchpadFingers(GamepadState* state);

    void releaseMouseAndTouch();

    static
    Uint32 longPressTimerCallback(Uint32 interval, void* param);

    static
    Uint32 touchpadMessageTimerCallback(Uint32 interval, void* param);

    static
    Uint32 mouseEmulationTimerCallback(Uint32 interval, void* param);

    static
    Uint32 releaseLeftButtonTimerCallback(Uint32 interval, void* param);

    static
    Uint32 releaseRightButtonTimerCallback(Uint32 interval, void* param);

    static
    Uint32 dragTimerCallback(Uint32 interval, void* param);

    SDL_Window* m_Window;
    bool m_MultiController;
    GamepadHotkeys::Bindings m_GamepadHotkeys;
    GamepadHotkeys::ButtonMapping m_GamepadButtonMapping;
    bool m_SwapMouseButtons;
    bool m_ReverseScrollDirection;
    bool m_SwapFaceButtons;

    bool m_MouseWasInVideoRegion;
    bool m_PendingMouseButtonsAllUpOnVideoRegionLeave;
    bool m_PointerRegionLockActive;
    bool m_PointerRegionLockToggledByUser;

    // Read by the mouse emulation timer
    static std::atomic<bool> s_MenuOpen;
    // Pressed while the menu was open, or released for it. The host must not see their release.
    uint32_t m_MenuMouseButtons;
    QSet<SDL_FingerID> m_MenuFingers;
    // What the host sees as pressed: SDL mouse button to Limelight button, and the last event of each finger
    QHash<int, int> m_MouseButtonsDown;
    QHash<SDL_FingerID, SDL_TouchFingerEvent> m_FingersDown;

    int m_GamepadMask;
    GamepadState m_GamepadState[MAX_GAMEPADS];
    QSet<short> m_KeysDown;
    bool m_FakeMouseCaptureActive;
    bool m_KeyboardCaptureActive;
    QString m_OldIgnoreDevices;
    QString m_OldIgnoreDevicesExcept;
#if HAVE_STEAM_CONTROLLER_DRIVER
    bool m_SteamHintChanged;
    QString m_OldHidapiSteamHint;
    SteamControllerHost* m_SteamHost;
    SteamControllerRunner* m_SteamController;
    std::shared_ptr<SteamControllerLink> m_SteamLinks[MAX_GAMEPADS];
    int m_SteamLinkGeneration[MAX_GAMEPADS];
#endif
    QStringList m_IgnoreDeviceGuids;
    StreamingPreferences::CaptureSysKeysMode m_CaptureSystemKeysMode;
    bool m_BackgroundGamepad;
    int m_MouseCursorCapturedVisibilityState;

    struct {
        KeyCombo keyCombo;
        SDL_Keycode keyCode;
        SDL_Scancode scanCode;
        bool enabled;
    } m_SpecialKeyCombos[KeyComboMax];

    SDL_TouchFingerEvent m_LastTouchDownEvent;
    SDL_TouchFingerEvent m_LastTouchUpEvent;
    SDL_TimerID m_LongPressTimer;
    int m_StreamWidth;
    int m_StreamHeight;
    bool m_AbsoluteMouseMode;
    bool m_AbsoluteTouchMode;
    bool m_DisabledTouchFeedback;

    SDL_TouchFingerEvent m_TouchDownEvent[MAX_FINGERS];
    SDL_TimerID m_LeftButtonReleaseTimer;
    SDL_TimerID m_RightButtonReleaseTimer;
    SDL_TimerID m_DragTimer;
    SDL_TimerID m_TouchpadMessageTimer;
    char m_DragButton;
    int m_NumFingersDown;
};
