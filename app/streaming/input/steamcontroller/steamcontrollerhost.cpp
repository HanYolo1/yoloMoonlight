// SPDX-License-Identifier: GPL-3.0-or-later
#include "steamcontrollerhost.h"

#include "SDL_compat.h"
#include <Limelight.h>

#include <algorithm>
#include <mutex>
#include <vector>

namespace {

const int MAX_STEAM_SLOTS = 16;   // the gamepad mask is 16 bits wide

struct Entry {
    std::shared_ptr<SteamControllerLink> link;
    int generation = 0;
    uint8_t number = 0;
    // The last state the link reported under this announcement, replayed when input resumes.
    bool haveState = false;
    int pressedHotkey = GamepadHotkeys::NoAction;
    int heldButtons = 0;     // Before button mapping
    int hiddenButtons = 0;   // Held for a hotkey or when the menu closed: hidden from the host until released
    int menuButtons = 0;     // The last state that the menu acted on
    int buttonFlags = 0;
    uint8_t lt = 0, rt = 0;
    short lsX = 0, lsY = 0, rsX = 0, rsY = 0;
    // A gyro sample reached the host under this announcement: it is zeroed on focus loss.
    bool gyroSeen = false;
};

struct Registry {
    std::mutex mutex;
    bool alive = false;
    bool suppressed = false;      // window unfocused with background gamepad input off
    bool menuOpen = false;        // the stream menu takes the input
    uint16_t mask = 0;
    GamepadHotkeys::Bindings hotkeys;
    GamepadHotkeys::ButtonMapping mapping;
    std::vector<Entry> entries;   // announced links

    // Under mutex: the controller number this link's generation is announced as, or -1.
    int numberFor(const SteamControllerLink& link, int generation) const {
        for (const Entry& e : entries) {
            if (e.link.get() == &link && e.generation == generation) return e.number;
        }
        return -1;
    }
    // Under mutex: the announcement of this link's generation, or null.
    Entry* find(const SteamControllerLink& link, int generation) {
        for (Entry& e : entries) {
            if (e.link.get() == &link && e.generation == generation) return &e;
        }
        return nullptr;
    }
    // Under mutex: the link announced as this controller number (the first in single-controller mode).
    Entry entryFor(uint16_t number) const {
        for (const Entry& e : entries) {
            if (e.number == number) return e;
        }
        return {};
    }
};

Registry& registry() {
    static Registry instance;
    return instance;
}

void discardPendingHotkeyEvents()
{
    SDL_FilterEvents([](void*, SDL_Event* event) -> int {
        return event->type != SDL_USEREVENT ||
               (event->user.code != SDL_CODE_STEAM_CONTROLLER_QUIT &&
                event->user.code != SDL_CODE_STEAM_CONTROLLER_HOTKEY &&
                event->user.code != SDL_CODE_STEAM_CONTROLLER_MENU);
    }, nullptr);
}

// Extra buttons are allowed because resting fingers report grip and stick touches.
int findPressedHotkey(const GamepadHotkeys::Bindings& hotkeys, int buttonFlags)
{
    for (int action = 0; action < GamepadHotkeys::ActionCount; ++action) {
        const int buttons = hotkeys.buttons[action];
        // This path doesn't support mouse control or the touchpad as a mouse
        if (GamepadHotkeys::isHold(action) || action == GamepadHotkeys::ToggleTouchpad || buttons == 0 || (buttonFlags & buttons) != buttons) continue;
        if (action == GamepadHotkeys::Disconnect) {
            const char* noGamepadQuit = SDL_getenv("NO_GAMEPAD_QUIT");
            if (noGamepadQuit != nullptr && SDL_strcmp(noGamepadQuit, "1") == 0) continue;
        }
        return action;
    }
    return GamepadHotkeys::NoAction;
}

// The buttons that the menu sees: the real ones, plus the left stick as up or down.
int menuButtons(const Entry& e, int previous)
{
    using namespace GamepadHotkeys;
    int buttons = e.heldButtons & AllButtons;
    if (e.lsY > ((previous & Up) ? 10000 : 20000)) buttons |= Up;
    if (e.lsY < -((previous & Down) ? 10000 : 20000)) buttons |= Down;
    return buttons;
}

// Under the registry mutex: input starts or stops reaching the host.
void setForwarding(const Registry& r, bool forward)
{
    for (const Entry& e : r.entries) {
        if (!forward) {
            // A button, stick or finger held across the focus change must not stay down on the
            // host: neutral state, and every touch of both pads cancelled.
            LiSendMultiControllerEvent((short)e.number, (short)r.mask, 0, 0, 0, 0, 0, 0, 0);
            LiSendControllerTouchEvent2((uint8_t)e.number, LI_TOUCH_EVENT_CANCEL_ALL, 0, 0, 0.0f, 0.0f, 0.0f);
            LiSendControllerTouchEvent2((uint8_t)e.number, LI_TOUCH_EVENT_CANCEL_ALL, 1, 0, 0.0f, 0.0f, 0.0f);
            if (e.gyroSeen) {
                // The host keeps the last gyro sample alive with fresh timestamps, so an always-on
                // gyro mapping would keep turning: an unfocused controller is not rotating as far
                // as the host is concerned (common-c's input stream sends zero gyro the same way).
                LiSendControllerMotionEvent((uint8_t)e.number, LI_MOTION_TYPE_GYRO, 0.0f, 0.0f, 0.0f);
            }
        }
        else {
            if (e.haveState && e.pressedHotkey == GamepadHotkeys::NoAction) {
                // The controller may have moved while nothing was forwarded: resume from its last state.
                LiSendMultiControllerEvent((short)e.number, (short)r.mask, e.buttonFlags, e.lt, e.rt, e.lsX, e.lsY, e.rsX, e.rsY);
            }
            // The host cancelled every contact and the decoder's dedup moved on while nothing was
            // forwarded: the link's next report resends its state, a fresh DOWN for every finger
            // on the pads (held across the change or begun while unfocused) and the current
            // motion sample. Lock-free, so it is safe to request under the registry mutex.
            e.link->requestInputReset();
        }
    }
}

}

SteamControllerHost::SteamControllerHost(const GamepadHotkeys::Bindings& hotkeys,
                                         const GamepadHotkeys::ButtonMapping& mapping)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.alive = true;
    r.hotkeys = hotkeys;
    // The face button swap applies to SDL controllers only
    r.mapping = GamepadHotkeys::resolveMapping(mapping, false);
    r.menuOpen = false;
    r.suppressed = false;   // a new session starts from the focus notifications it receives
}

SteamControllerHost::~SteamControllerHost()
{
    shutdown();
}

void SteamControllerHost::shutdown()
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (!r.alive) return;
    r.alive = false;
    r.entries.clear();

    // The SDL event queue can outlive the stream, so remove any pending shortcut events.
    discardPendingHotkeyEvents();
}

void SteamControllerHost::setActiveGamepadMask(uint16_t mask)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.mask = mask;
}

void SteamControllerHost::announce(uint8_t controllerNumber, const std::shared_ptr<SteamControllerLink>& link, int generation)
{
    if (controllerNumber >= MAX_STEAM_SLOTS || !link) return;
    const uint16_t capabilities = link->capabilities();
    const uint32_t supported = SteamControllerCore::supportedButtonFlags();
    Registry& r = registry();
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!r.alive) return;
        r.entries.erase(std::remove_if(r.entries.begin(), r.entries.end(), [&](const Entry& e) { return e.link == link; }), r.entries.end());
        Entry entry;
        entry.link = link;
        entry.generation = generation;
        entry.number = controllerNumber;
        r.entries.push_back(entry);
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Sending controller arrival: player %d type %u caps 0x%x buttons 0x%x (Steam Controller %s, mask 0x%x)",
                    controllerNumber, LI_CTYPE_STEAM, capabilities, supported, link->name().c_str(), r.mask);
        LiSendControllerArrivalEvent(controllerNumber, r.mask, LI_CTYPE_STEAM, supported, capabilities);
    }
    // Resend state and pad DOWNs; attributes and battery right after the arrival when known
    // (the link calls back into linkAttributes()/linkBattery(), which look the number up).
    link->requestInputReset();
    link->replayForArrival(generation);
}

void SteamControllerHost::retire(const std::shared_ptr<SteamControllerLink>& link, uint8_t controllerNumber, uint16_t newMask)
{
    if (controllerNumber >= MAX_STEAM_SLOTS) return;
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.entries.erase(std::remove_if(r.entries.begin(), r.entries.end(), [&](const Entry& e) { return e.link == link; }), r.entries.end());
    r.mask = newMask;
    if (!r.alive) return;
    LiSendMultiControllerEvent(controllerNumber, newMask, 0, 0, 0, 0, 0, 0, 0);
}

void SteamControllerHost::unpackEvent(const void* data1, const void* data2, int& linkId, int& generation, int& kind)
{
    linkId = (int)(uintptr_t)data1;
    uintptr_t packed = (uintptr_t)data2;
    kind = (int)(packed >> 24);
    generation = (int)(packed & 0xFFFFFF);
}

void SteamControllerHost::pushEvent(const SteamControllerLink& link, int generation, EventKind kind)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_STEAM_CONTROLLER_LINK;
    event.user.data1 = (void*)(uintptr_t)link.id();
    event.user.data2 = (void*)(uintptr_t)(((uintptr_t)kind << 24) | ((uintptr_t)generation & 0xFFFFFF));
    SDL_PushEvent(&event);
}

// ----- host callbacks -----

void SteamControllerHost::clSteamHaptic(uint16_t controllerNumber, uint8_t length, const uint8_t* report)
{
    if (controllerNumber >= MAX_STEAM_SLOTS || report == nullptr || length == 0) return;
    Entry entry;
    {
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!r.alive) return;
        entry = r.entryFor(controllerNumber);
    }
    if (entry.link) entry.link->steamHaptic(report, length, SteamController::nowMs(), entry.generation);
}

void SteamControllerHost::clSteamSettings(uint16_t controllerNumber, uint8_t command, uint8_t count, const uint8_t* triples)
{
    // A Bluetooth LE link advertises LI_CCAP_STEAM_SETTINGS and relays the write to its firmware
    // (minus the reserved ids). USB and puck links do not take host settings writes, as in the
    // Android client; a host that sends them anyway is ignored.
    if (controllerNumber >= MAX_STEAM_SLOTS) return;
    Entry entry;
    {
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!r.alive) return;
        entry = r.entryFor(controllerNumber);
    }
    if (entry.link && entry.link->hostSettings(command, count, triples, SteamController::nowMs(), entry.generation)) {
        return;
    }
    static bool logged;
    if (!logged) {
        logged = true;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Steam Controller: ignoring host settings 0x%02x (%u triples) for player %u; only a Bluetooth LE link takes them (USB/puck links keep their own link settings)",
                    command, count, controllerNumber);
    }
}

bool SteamControllerHost::rumble(uint16_t controllerNumber, uint16_t lowFreqMotor, uint16_t highFreqMotor)
{
    if (controllerNumber >= MAX_STEAM_SLOTS) return false;
    Entry entry;
    {
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!r.alive) return false;
        entry = r.entryFor(controllerNumber);
    }
    return entry.link && entry.link->rumble(lowFreqMotor, highFreqMotor, SteamController::nowMs(), entry.generation);
}

bool SteamControllerHost::setMotionEventState(uint16_t controllerNumber, uint8_t motionType, uint16_t reportRateHz)
{
    if (controllerNumber >= MAX_STEAM_SLOTS) return false;
    Entry entry;
    {
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (!r.alive) return false;
        entry = r.entryFor(controllerNumber);
    }
    if (!entry.link || !entry.link->setMotionRate(motionType, reportRateHz, entry.generation)) return false;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Steam Controller %s: motion type %u at %u Hz (host request)",
                entry.link->name().c_str(), motionType, reportRateHz);
    return true;
}

// ----- focus policy (main thread) -----

void SteamControllerHost::notifyWindowFocus(bool focused, bool backgroundGamepad)
{
    const bool suppress = !focused && !backgroundGamepad;
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (r.suppressed == suppress) return;
    r.suppressed = suppress;
    if (!r.alive) return;
    if (suppress) {
        // A HID report can queue a shortcut behind the focus-loss event. With the registry
        // mutex held, cancel pending shortcuts before any more reports can be handled.
        discardPendingHotkeyEvents();
    }
    // The host already sees a neutral controller while the menu is open
    if (!r.menuOpen) setForwarding(r, !suppress);
}

void SteamControllerHost::setMenuOpen(bool open)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (r.menuOpen == open) return;
    r.menuOpen = open;
    if (!r.alive) return;
    for (Entry& e : r.entries) {
        if (open) e.menuButtons = menuButtons(e, 0);
        else {
            e.hiddenButtons = e.heldButtons & GamepadHotkeys::AllButtons;
            e.buttonFlags = GamepadHotkeys::mapButtons(r.mapping, e.heldButtons & ~e.hiddenButtons);
        }
    }
    if (!r.suppressed) setForwarding(r, !open);
}

bool SteamControllerHost::buttonsHeld()
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (const Entry& e : r.entries) {
        if (r.alive && (e.heldButtons & GamepadHotkeys::AllButtons)) return true;
    }
    return false;
}

bool SteamControllerHost::inputSuppressed()
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.suppressed;
}

// ----- listener (driver threads, link mutex held) -----

void SteamControllerHost::linkConnected(SteamControllerLink& link, int generation)
{
    pushEvent(link, generation, LinkConnected);
}

void SteamControllerHost::linkDisconnected(SteamControllerLink& link, int generation)
{
    pushEvent(link, generation, LinkDisconnected);
}

void SteamControllerHost::linkState(SteamControllerLink& link, int generation, int buttonFlags, uint8_t lt, uint8_t rt,
                                    short lsX, short lsY, short rsX, short rsY)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    Entry* e = r.alive ? r.find(link, generation) : nullptr;
    if (e == nullptr) return;
    const int hotkey = findPressedHotkey(r.hotkeys, buttonFlags);
    const int previousHotkey = e->pressedHotkey;
    e->heldButtons = buttonFlags;
    e->hiddenButtons &= buttonFlags;
    if (hotkey != GamepadHotkeys::NoAction && hotkey != previousHotkey) {
        // Also hide the rest of the combination while it is let go one button at a time
        e->hiddenButtons |= buttonFlags & GamepadHotkeys::AllButtons;
    }
    // Hotkeys use the real buttons. Everything after this uses what the host should see.
    buttonFlags = GamepadHotkeys::mapButtons(r.mapping, buttonFlags & ~e->hiddenButtons);
    // Remember the current state while suppressed; focus regain replays it unless
    // it contains a hotkey combination.
    e->haveState = true;
    e->pressedHotkey = hotkey;
    e->buttonFlags = buttonFlags; e->lt = lt; e->rt = rt;
    e->lsX = lsX; e->lsY = lsY; e->rsX = rsX; e->rsY = rsY;
    if (r.suppressed) return;
    if (hotkey != GamepadHotkeys::NoAction) {
        // Consume the held combination, including extra grip/touch flags, so the
        // host never sees it after the neutral state or on a focus regain.
        if (hotkey != previousHotkey) {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Detected gamepad hotkey %d", hotkey);
            LiSendMultiControllerEvent((short)e->number, (short)r.mask, 0, 0, 0, 0, 0, 0, 0);
            SDL_Event event = {};
            // Only the streaming loop handles these shortcuts.
            event.type = SDL_USEREVENT;
            if (hotkey == GamepadHotkeys::Disconnect) {
                event.user.code = SDL_CODE_STEAM_CONTROLLER_QUIT;
            }
            else {
                event.user.code = SDL_CODE_STEAM_CONTROLLER_HOTKEY;
                event.user.data1 = (void*)(uintptr_t)hotkey;
            }
            SDL_PushEvent(&event);
        }
        if (r.menuOpen) e->menuButtons = menuButtons(*e, e->menuButtons);
        return;
    }
    if (r.menuOpen) {
        const int buttons = menuButtons(*e, e->menuButtons);
        const int pressed = buttons & ~e->menuButtons;
        e->menuButtons = buttons;
        // The start of a hotkey, such as Select with L1, must not move or choose anything
        if (pressed != 0 && !GamepadHotkeys::startsHotkey(r.hotkeys, e->heldButtons & GamepadHotkeys::AllButtons)) {
            SDL_Event event = {};
            event.type = SDL_USEREVENT;
            event.user.code = SDL_CODE_STEAM_CONTROLLER_MENU;
            event.user.data1 = (void*)(uintptr_t)pressed;
            SDL_PushEvent(&event);
        }
        return;
    }
    LiSendMultiControllerEvent((short)e->number, (short)r.mask, buttonFlags, lt, rt, lsX, lsY, rsX, rsY);
}

void SteamControllerHost::linkTouch(SteamControllerLink& link, int generation, uint8_t touchpadIndex, uint8_t eventType,
                                    uint32_t pointerId, float x, float y, float pressure)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    int number = r.alive ? r.numberFor(link, generation) : -1;
    if (number < 0 || r.suppressed || r.menuOpen) return;
    LiSendControllerTouchEvent2((uint8_t)number, eventType, touchpadIndex, pointerId, x, y, pressure);
}

void SteamControllerHost::linkMotion(SteamControllerLink& link, int generation, uint8_t motionType, float x, float y, float z)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    Entry* e = r.alive ? r.find(link, generation) : nullptr;
    if (e == nullptr) return;
    if (motionType == LI_MOTION_TYPE_GYRO) e->gyroSeen = true;
    if (r.suppressed || r.menuOpen) return;
    LiSendControllerMotionEvent((uint8_t)e->number, motionType, x, y, z);
}

void SteamControllerHost::linkBattery(SteamControllerLink& link, int generation, uint8_t state, uint8_t percent)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    int number = r.alive ? r.numberFor(link, generation) : -1;
    if (number < 0) return;
    LiSendControllerBatteryEvent((uint8_t)number, state, percent);
}

void SteamControllerHost::linkAttributes(SteamControllerLink& link, int generation, const SteamControllerAttributes& attributes)
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    int number = r.alive ? r.numberFor(link, generation) : -1;
    if (number < 0) return;
    LI_STEAM_CONTROLLER_ATTRIBUTES li = attributes.toLi();
    int err = LiSendSteamControllerAttributesEvent((uint8_t)number, &li);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Steam Controller %s: firmware attributes sent for player %d (valid mask 0x%02x, rc %d)",
                link.name().c_str(), number, attributes.validMask, err);
}
