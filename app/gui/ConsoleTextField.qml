import QtQuick 2.9
import QtQuick.Templates 2.12 as T
import SdlGamepadKeyNavigation 1.0
import QtQuick.Window 2.2
import "ConsoleKeyboardService.js" as Keyboard
import "ConsoleStyle.js" as Style

T.TextField {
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
    // Newer Material styles float the placeholder above the field, where it gets clipped
    Text {
        x: field.leftPadding
        width: field.width - field.leftPadding - field.rightPadding
        height: field.height
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        visible: !field.length && !field.preeditText
        text: field.placeholderText
        font: field.font
        color: field.placeholderTextColor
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
