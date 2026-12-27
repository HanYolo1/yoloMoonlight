#pragma once

#include <QTimer>
#include <QEvent>
#include <QHash>
#include <QSet>
#include <QPair>
#include <QPointer>
#include <QWindow>

#include "SDL_compat.h"

#include "settings/streamingpreferences.h"

class SdlGamepadKeyNavigation : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int connectedGamepads READ connectedGamepads NOTIFY navigationStateChanged)
    Q_PROPERTY(QString inputMethod READ inputMethod NOTIFY navigationStateChanged)
    Q_PROPERTY(QString controllerFamily READ controllerFamily NOTIFY navigationStateChanged)

public:
    SdlGamepadKeyNavigation(StreamingPreferences* prefs);

    ~SdlGamepadKeyNavigation();

    int connectedGamepads() const { return m_Gamepads.size(); }
    QString inputMethod() const { return m_InputMethod; }
    QString controllerFamily() const { return m_ControllerFamily; }
    Q_INVOKABLE bool currentUiNavMode() const { return m_UiNavMode; }
    Q_INVOKABLE void enable();

    Q_INVOKABLE void disable();

    // While a stream connects, menu navigation is off because the session owns the
    // controllers. This watches only the Back button and leaves everything else alone.
    // Stop it before the session starts or finishes using controllers.
    Q_INVOKABLE void startCancelWatch();
    Q_INVOKABLE void stopCancelWatch();

    Q_INVOKABLE void notifyWindowFocus(bool hasFocus, bool visible = false);

    Q_INVOKABLE static void requestWindowActivation(QWindow* window);

    Q_INVOKABLE void setUiNavMode(bool settingsMode);

    Q_INVOKABLE int getConnectedGamepads();

    // Report the next button combination instead of navigating with it. The
    // result arrives in buttonCaptureFinished() once every button is released.
    Q_INVOKABLE void startButtonCapture();
    Q_INVOKABLE void cancelButtonCapture();

    // Names the physical buttons for a set of GamepadHotkeys::Button flags. The
    // family and swap state are parameters so that QML bindings follow them.
    Q_INVOKABLE static QString buttonNames(int buttons, const QString& family, bool swapFaceButtons);

signals:
    void navigationStateChanged();
    void controllerConnected();
    void triggerPressed(int direction);
    void cancelPressed();
    void buttonCaptureChanged(int buttons);
    // 0 means that the capture was cancelled
    void buttonCaptureFinished(int buttons);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    friend class ControllerNavigationTest;
    static QString familyForControllerType(int type);
    void noteController(SDL_GameController* controller);
    QString m_InputMethod = "keyboard";
    QString m_ControllerFamily = "xbox";
    bool m_SendingKey = false;
    void sendKey(QEvent::Type type, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                 QWindow* target = nullptr, bool autoRepeat = false);

    void releaseControllerKeys();
    void captureButton(const SDL_ControllerButtonEvent& event);
    void finishButtonCapture(int buttons);
    void suppressHeldTriggers();

    void updateTimerState();

private slots:
    void onPollingTimerFired();
    void onCancelTimerFired();

private:
    StreamingPreferences* m_Prefs;
    QTimer* m_PollingTimer;
    QTimer* m_CancelTimer;
    struct CancelController {
        SDL_GameController* controller;
        bool polled; // The first poll only finds out what is already held
        bool held;
    };
    QList<CancelController> m_CancelControllers;
    bool m_WatchingCancel = false;
    QList<SDL_GameController*> m_Gamepads;
    bool m_Enabled;
    bool m_UiNavMode;
    bool m_FirstPoll;
    bool m_HasFocus;
    bool m_WindowVisible = false;
    bool m_CapturingButtons = false;
    SDL_JoystickID m_CaptureController = -1;
    int m_CaptureHeld = 0;
    int m_CaptureButtons = 0;
    Uint32 m_LastAxisNavigationEventTime;
    // Popups can change navigation mode during a button press. Its release
    // must still match the key and modifiers sent for that same press.
    struct ControllerKey {
        Qt::Key key;
        Qt::KeyboardModifiers modifiers;
        QPointer<QWindow> window;
        Uint32 nextRepeat = 0;
        bool repeatable = false;
        bool navigationMode = false;
    };
    QHash<quint64, ControllerKey> m_PressedControllerKeys;
    QSet<SDL_JoystickID> m_SuppressedAxes;
    QSet<QPair<SDL_JoystickID, int>> m_HeldTriggers;
};
