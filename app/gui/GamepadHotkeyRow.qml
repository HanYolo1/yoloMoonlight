import QtQuick 2.9
import QtQuick.Window 2.2
import SdlGamepadKeyNavigation 1.0
import StreamingPreferences 1.0
import "ConsoleStyle.js" as Style

ConsoleSettingRow {
    id: row
    property int action
    property var dialog
    readonly property int buttons: StreamingPreferences.gamepadHotkeys[action]
    readonly property bool hold: action === StreamingPreferences.GH_MOUSE
    readonly property string buttonText: {
        if (buttons === 0) return qsTr("Off")
        var names = SdlGamepadKeyNavigation.buttonNames(buttons, SdlGamepadKeyNavigation.controllerFamily,
                                                        StreamingPreferences.swapFaceButtons)
        return hold ? qsTr("Hold %1").arg(names) : names
    }
    editor: ConsoleButton {
        id: value
        objectName: "gamepadHotkeyValue"
        focusPolicy: Qt.NoFocus
        text: row.buttonText
        topPadding: Style.px(8, Window.window)
        bottomPadding: topPadding
        implicitHeight: Math.max(Style.px(48, Window.window), contentItem.implicitHeight + topPadding + bottomPadding)
        contentItem: ConsoleText {
            text: value.text
            font.pixelSize: Style.typeSize("secondary", value.Window.window)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
        function openSettingsEditor() { row.dialog.openFor(row) }
        onClicked: { row.forceActiveFocus(); openSettingsEditor() }
    }
}
