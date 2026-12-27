import QtQuick 2.9
import QtQuick.Controls 2.5
import QtQuick.Window 2.2
import SdlGamepadKeyNavigation 1.0
import StreamingPreferences 1.0
import "ConsoleStyle.js" as Style

// A picture of the controller that shows what its buttons do while streaming.
NavigableDialog {
    id: dialog
    objectName: "controllerLayoutDialog"
    // Labels of all hotkeys, indexed by StreamingPreferences.GamepadHotkey
    property var actionNames: []
    // "views" shows the layouts, "buttons" picks a button to change and "targets" picks what it sends
    property string mode: "views"
    property int view: 0
    property int buttonIndex: 0
    readonly property int gamesView: 0
    readonly property int changeView: 1
    readonly property int mouseView: 2
    readonly property int firstHotkeyView: 3
    readonly property string family: SdlGamepadKeyNavigation.controllerFamily
    readonly property bool swapped: StreamingPreferences.swapFaceButtons
    readonly property int hotkeyAction: view - firstHotkeyView
    readonly property int hotkeyButtons: view >= firstHotkeyView ? StreamingPreferences.gamepadHotkeys[hotkeyAction] : 0

    title: qsTr("Controller layout")
    tabNavigation: false
    // Escape goes back one list at a time in goBack(). The popup must not also close itself.
    closePolicy: Popup.CloseOnPressOutside
    enter: Transition { }
    exit: Transition { }
    topPadding: 0
    width: Math.min(Style.px(1180, hostWindow), (Overlay.overlay ? Overlay.overlay.width : 1280) - Style.px(32, hostWindow))
    footer: Item { height: 0 }

    readonly property string explanation: {
        var mouse = StreamingPreferences.gamepadHotkeys[StreamingPreferences.GH_MOUSE]
        var toggle = SdlGamepadKeyNavigation.buttonNames(mouse, family, swapped)
        if (mode === "targets") return qsTr("Choose what %1 sends to games.").arg(picture.buttonName(picture.sdlButtons[buttonIndex]))
        if (mode === "buttons" || view === changeView)
            return qsTr("Changes apply in games. Menus, hotkeys and mouse control keep the real buttons. Triggers and sticks can't be changed.")
        if (view === gamesView)
            return StreamingPreferences.gamepadButtonMap.some(function(sent) { return sent !== 0 }) ? qsTr("Games receive these buttons, with your changes.") :
                   swapped ? qsTr("Games receive these buttons. A/B and X/Y are swapped in your settings.")
                           : qsTr("Games receive every button as it is labeled here.")
        if (view === mouseView)
            return mouse ? qsTr("Hold %1 for a second and let go to turn mouse control on or off.").arg(toggle)
                         : qsTr("The hotkey that turns on mouse control is off.")
        if (hotkeyButtons === 0) return qsTr("This hotkey is off.")
        var names = SdlGamepadKeyNavigation.buttonNames(hotkeyButtons, family, swapped)
        return hotkeyAction === StreamingPreferences.GH_MOUSE ? qsTr("Hold %1 for a second, then let go.").arg(names)
                                                             : qsTr("Press %1 together.").arg(names)
    }

    function rowText(row) {
        if (row.action === "close") return qsTr("Close")
        if (row.action === "back") return qsTr("Back")
        if (row.action === "reset") return qsTr("Restore default buttons")
        if (mode === "views")
            return row.value === gamesView ? qsTr("In games") : row.value === changeView ? qsTr("Change buttons") :
                   row.value === mouseView ? qsTr("Mouse control") : actionNames[row.value - firstHotkeyView]
        if (mode === "buttons")
            return picture.buttonSummary(picture.sdlButtons[row.value], picture.buttonName(picture.sdlButtons[row.value]))
        return row.value < 0 ? qsTr("Nothing") : picture.buttonName(picture.sdlButtons[row.value])
    }
    function rowSelected(row) {
        if (row.action) return false
        if (mode === "views") return view === row.value
        if (mode === "buttons") return buttonIndex === row.value
        var sent = picture.sentButton(picture.sdlButtons[buttonIndex])
        return row.value < 0 ? sent === 0 : sent === picture.sdlButtons[row.value]
    }
    function show(newMode, value) {
        var model = []
        var i
        if (newMode === "views") {
            for (i = 0; i < firstHotkeyView + actionNames.length; ++i) model.push({ value: i })
            model.push({ action: "close" })
        } else if (newMode === "buttons") {
            for (i = 0; i < picture.sdlButtons.length; ++i) model.push({ value: i })
            model.push({ action: "reset" }, { action: "back" })
        } else {
            // The first 15 buttons exist on every controller type that the host emulates
            for (i = 0; i < 15; ++i) model.push({ value: i })
            model.push({ value: -1 }, { action: "back" })
        }
        rows.model = []
        mode = newMode
        rows.model = model
        rows.forceLayout()
        for (i = 0; i < model.length; ++i)
            if (!model[i].action && (newMode === "targets" ? rowSelected(model[i]) : model[i].value === value)) break
        focusRow(i < model.length ? i : 0)
    }
    function focusRow(index) {
        index = Math.max(0, Math.min(rows.count - 1, index))
        rows.currentIndex = index
        rows.positionViewAtIndex(index, ListView.Contain)
        if (rows.currentItem) rows.currentItem.forceActiveFocus()
    }
    function rowFocused(row) {
        if (row.action) return
        if (mode === "views") view = row.value
        else if (mode === "buttons") buttonIndex = row.value
    }
    function activateRow(row) {
        if (row.action === "reset") StreamingPreferences.resetGamepadButtonMapping()
        else if (row.action) goBack()
        else if (mode === "views") { if (row.value === changeView) show("buttons", 0) }
        else if (mode === "buttons") show("targets", 0)
        else {
            StreamingPreferences.setGamepadButtonMapping(buttonIndex, row.value < 0 ? -1 : picture.sdlButtons[row.value])
            show("buttons", buttonIndex)
        }
    }
    function goBack() {
        if (mode === "targets") show("buttons", buttonIndex)
        else if (mode === "buttons") show("views", changeView)
        else close()
    }
    function hintKey(action) {
        return hostWindow && typeof hostWindow.controllerLabel === "function" ? hostWindow.controllerLabel(action) : ""
    }

    contentItem: FocusScope {
        focus: true
        // Based on the dialog's width, because the width of the content is only set during layout
        implicitHeight: (dialog.availableWidth - rows.width - Style.px(24, dialog.hostWindow)) * picture.designHeight / picture.designWidth + note.height + hints.height + Style.px(32, dialog.hostWindow)
        Keys.onEscapePressed: dialog.goBack()
        Keys.onBackPressed: dialog.goBack()
        ListView {
            id: rows
            objectName: "controllerLayoutRows"
            width: Style.px(300, dialog.hostWindow)
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            spacing: Style.px(4, dialog.hostWindow)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            ScrollBar.vertical: ConsoleScrollBar { policy: rows.contentHeight > rows.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
            delegate: ConsoleListRow {
                id: rowButton
                width: rows.width - Style.px(12, dialog.hostWindow)
                height: Math.max(Style.px(48, dialog.hostWindow), contentItem.implicitHeight + Style.px(12, dialog.hostWindow))
                text: dialog.rowText(modelData)
                selected: dialog.rowSelected(modelData)
                contentItem: ConsoleText {
                    text: rowButton.text
                    wrapMode: Text.Wrap
                    verticalAlignment: Text.AlignVCenter
                    color: rowButton.selected || rowButton.activeFocus ? Style.text : Style.muted
                }
                onActiveFocusChanged: if (activeFocus) dialog.rowFocused(modelData)
                onClicked: { dialog.focusRow(index); dialog.activateRow(modelData) }
                Keys.onUpPressed: dialog.focusRow(index - 1)
                Keys.onDownPressed: dialog.focusRow(index + 1)
                Keys.onRightPressed: if (dialog.mode === "views" && modelData.value === dialog.changeView) dialog.activateRow(modelData)
                Keys.onLeftPressed: if (dialog.mode !== "views") dialog.goBack()
            }
        }
        ControllerPicture {
            id: picture
            objectName: "controllerPicture"
            anchors.left: rows.right
            anchors.leftMargin: Style.px(24, dialog.hostWindow)
            anchors.right: parent.right
            height: width * designHeight / designWidth
            family: dialog.family
            swapped: dialog.swapped
            buttonMap: StreamingPreferences.gamepadButtonMap
            selectedButton: dialog.mode === "views" ? 0 : sdlButtons[dialog.buttonIndex]
            mouseControl: dialog.mode === "views" && dialog.view === dialog.mouseView
            hotkey: dialog.mode === "views" && dialog.view >= dialog.firstHotkeyView
            hotkeyButtons: dialog.hotkeyButtons
        }
        ConsoleText {
            id: note
            objectName: "controllerLayoutNote"
            anchors.left: picture.left
            anchors.right: picture.right
            anchors.top: picture.bottom
            anchors.topMargin: Style.px(16, dialog.hostWindow)
            role: "secondary"
            // Room for two lines, so that the dialog keeps its size
            height: Style.px(56, dialog.hostWindow)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: dialog.explanation
        }
        Row {
            id: hints
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: Style.px(24, dialog.hostWindow)
            visible: SdlGamepadKeyNavigation.inputMethod === "controller" || SdlGamepadKeyNavigation.inputMethod === "keyboard"
            Repeater {
                model: ["confirm", "back"]
                delegate: Row {
                    spacing: Style.px(8, dialog.hostWindow)
                    ConsoleGlyph { key: dialog.hintKey(modelData); gamepad: SdlGamepadKeyNavigation.inputMethod === "controller" }
                    ConsoleText { role: "secondary"; text: modelData === "confirm" ? qsTr("Select") : qsTr("Back") }
                }
            }
        }
    }
    onAboutToShow: { view = gamesView; buttonIndex = 0 }
    onOpened: show("views", gamesView)
}
