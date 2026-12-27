import QtQuick 2.9
import QtQuick.Controls 2.5
import QtQuick.Window 2.2
import SdlGamepadKeyNavigation 1.0
import StreamingPreferences 1.0
import "ConsoleStyle.js" as Style

// Shows one controller hotkey and records a new button combination for it.
NavigableDialog {
    id: dialog
    objectName: "gamepadHotkeyDialog"
    property var ownerRow: null
    // Labels of all hotkeys, indexed by StreamingPreferences.GamepadHotkey
    property var actionNames: []
    property bool listening: false
    property int heldButtons: 0
    property string problem: ""
    readonly property int cancelButton: 0x2000 // GamepadHotkeys::B
    property bool hasController: SdlGamepadKeyNavigation.connectedGamepads > 0

    function names(buttons) {
        return SdlGamepadKeyNavigation.buttonNames(buttons, SdlGamepadKeyNavigation.controllerFamily,
                                                   StreamingPreferences.swapFaceButtons)
    }
    function openFor(row) {
        ownerRow = row
        title = row.settingsLabel
        problem = ""
        open()
    }
    function listen() {
        problem = ""
        heldButtons = 0
        listening = true
        cancelAction.forceActiveFocus()
        SdlGamepadKeyNavigation.startButtonCapture()
    }
    function captured(buttons) {
        listening = false
        if (buttons === 0 || buttons === cancelButton) {
            // Cancelled, so keep the hotkey as it was
        } else if (StreamingPreferences.setGamepadHotkey(ownerRow.action, buttons)) {
            close()
            return
        } else {
            var other = StreamingPreferences.gamepadHotkeyConflict(ownerRow.action, buttons)
            problem = other >= 0 ? qsTr("%1 clashes with “%2”. Try different buttons.").arg(names(buttons)).arg(actionNames[other])
                                 : qsTr("Use at least two buttons, so that games can still use %1.").arg(names(buttons))
        }
        focusFirstAction()
    }
    function focusFirstAction() {
        if (changeAction.enabled) changeAction.forceActiveFocus()
        else cancelAction.forceActiveFocus()
    }

    tabNavigation: false
    // While it waits for buttons, Escape only stops the waiting
    closePolicy: listening ? Popup.CloseOnPressOutside : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition { }
    exit: Transition { }
    width: Math.min(Style.px(640, hostWindow), (Overlay.overlay ? Overlay.overlay.width : 800) - Style.px(48, hostWindow))
    footer: Item { height: 0 }

    Connections {
        target: SdlGamepadKeyNavigation
        enabled: dialog.listening
        function onButtonCaptureChanged(buttons) { dialog.heldButtons = buttons }
        function onButtonCaptureFinished(buttons) { dialog.captured(buttons) }
    }

    contentItem: FocusScope {
        focus: true
        implicitHeight: column.implicitHeight
        Keys.onEscapePressed: function(event) {
            event.accepted = dialog.listening
            if (dialog.listening) SdlGamepadKeyNavigation.cancelButtonCapture()
        }
        Column {
            id: column
            width: parent.width
            spacing: Style.px(24, dialog.hostWindow)
            ConsoleText {
                objectName: "gamepadHotkeyCurrent"
                width: parent.width
                role: "title"
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: !dialog.listening ? (dialog.ownerRow ? dialog.ownerRow.buttonText : "") :
                      dialog.heldButtons ? dialog.names(dialog.heldButtons) : qsTr("Waiting for buttons…")
            }
            ConsoleText {
                objectName: "gamepadHotkeyMessage"
                width: parent.width
                role: "secondary"
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: dialog.problem && !dialog.listening ? Style.warning : Style.muted
                text: dialog.listening ? qsTr("Hold the buttons together, then let go. Triggers and stick movement can't be used. Press only %1 to cancel.").arg(dialog.names(dialog.cancelButton)) :
                      dialog.problem ? dialog.problem :
                      !dialog.hasController ? qsTr("Connect a controller to change this hotkey.") :
                      dialog.ownerRow ? dialog.ownerRow.description : ""
            }
            Flow {
                anchors.right: parent.right
                spacing: Style.px(12, dialog.hostWindow)
                ConsoleButton {
                    id: changeAction
                    objectName: "gamepadHotkeyChange"
                    visible: !dialog.listening
                    enabled: dialog.hasController
                    text: qsTr("Change")
                    onClicked: dialog.listen()
                    Keys.onRightPressed: (offAction.visible ? offAction : cancelAction).forceActiveFocus()
                }
                ConsoleButton {
                    id: offAction
                    objectName: "gamepadHotkeyOff"
                    visible: !dialog.listening && !!dialog.ownerRow && dialog.ownerRow.buttons !== 0
                    text: qsTr("Turn off")
                    onClicked: { StreamingPreferences.setGamepadHotkey(dialog.ownerRow.action, 0); dialog.close() }
                    Keys.onLeftPressed: if (changeAction.enabled) changeAction.forceActiveFocus()
                    Keys.onRightPressed: cancelAction.forceActiveFocus()
                }
                ConsoleButton {
                    id: cancelAction
                    objectName: "gamepadHotkeyCancel"
                    text: qsTr("Cancel")
                    onClicked: if (dialog.listening) SdlGamepadKeyNavigation.cancelButtonCapture(); else dialog.close()
                    Keys.onLeftPressed: if (offAction.visible) offAction.forceActiveFocus(); else if (changeAction.visible && changeAction.enabled) changeAction.forceActiveFocus()
                }
            }
        }
    }
    onOpened: focusFirstAction()
    onClosed: {
        if (listening) {
            listening = false
            SdlGamepadKeyNavigation.cancelButtonCapture()
        }
        Qt.callLater(function() { if (ownerRow && ownerRow.visible && ownerRow.enabled) ownerRow.forceActiveFocus() })
    }
}
