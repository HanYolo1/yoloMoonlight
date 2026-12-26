import QtQuick 2.9
import QtQuick.Controls 2.5
import SdlGamepadKeyNavigation 1.0
import QtQuick.Window 2.2
import "ConsoleKeyboardService.js" as Keyboard
import "ConsoleStyle.js" as Style

TextField {
    id: field
    selectByMouse: true
    selectionColor: Style.text
    selectedTextColor: Style.surface
    property bool addressInput: false
    font.family: "Inter"
    font.pixelSize: Style.typeSize("body", Window.window)
    color: Style.text
    placeholderTextColor: Style.caption
    implicitWidth: Style.px(160, Window.window)
    implicitHeight: Style.px(48, Window.window)
    leftPadding: Style.px(16, Window.window); rightPadding: leftPadding
    topPadding: 0; bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    background: Rectangle {
        color: Style.background
        radius: Style.px(6, field.Window.window)
        border.width: Style.px(1, field.Window.window)
        border.color: field.activeFocus ? Style.text : Style.disabled
        ConsoleFocus { focused: field.activeFocus; radius: parent.radius }
    }
    property bool controllerEditing: SdlGamepadKeyNavigation.inputMethod === "controller"
    function openKeyboard() { Keyboard.openFor(field, Window.window, addressInput || (inputMethodHints & (Qt.ImhDigitsOnly | Qt.ImhFormattedNumbersOnly)) !== 0, null) }
    Keys.onPressed: function(event) {
        event.accepted = false
        if (controllerEditing && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
            openKeyboard()
            event.accepted = true
        }
    }
}
