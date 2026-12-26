import QtQuick 2.9
import QtQuick.Window 2.2
import SdlGamepadKeyNavigation 1.0
import "ConsoleStyle.js" as Style

// The drawing uses its own coordinates, designWidth by designHeight, and scales to fit.
Item {
    id: picture
    readonly property int designWidth: 800
    readonly property int designHeight: 400
    readonly property real unit: width / designWidth
    property string family: "xbox"
    property bool swapped: false
    property bool mouseControl: false
    property bool hotkey: false
    property int hotkeyButtons: 0
    // The real button that is being changed
    property int selectedButton: 0
    // What each button sends, indexed by SDL_GameControllerButton: 0 for the default, -1 for nothing
    property var buttonMap: []
    // GamepadHotkeys::SdlButtonMap
    readonly property var sdlButtons: [0x1000, 0x2000, 0x4000, 0x8000, 0x20, 0x400, 0x10, 0x40, 0x80, 0x100, 0x200,
                                       0x1, 0x2, 0x4, 0x8, 0x200000, 0x10000, 0x20000, 0x40000, 0x80000, 0x100000]

    // GamepadHotkeys::Button values
    readonly property int buttonA: 0x1000
    readonly property int buttonB: 0x2000
    readonly property int buttonX: 0x4000
    readonly property int buttonY: 0x8000
    readonly property int directions: 0x000F

    readonly property bool sony: family === "playstation"
    readonly property point upperLeft: Qt.point(290, 190)
    readonly property point lowerLeft: Qt.point(342, 268)
    readonly property point leftStick: sony ? lowerLeft : upperLeft
    readonly property point dpad: sony ? upperLeft : lowerLeft

    // x, y: the control. side, labelY: its label, where side 0 is above the controller.
    readonly property var controls: [
        { key: "lt", mask: 0, x: 280, y: 78, side: -1, labelY: 50 },
        { key: "lb", mask: 0x0100, x: 280, y: 112, side: -1, labelY: 112 },
        { key: "stick", mask: 0x0040, x: leftStick.x, y: leftStick.y, side: -1, labelY: sony ? 268 : 190 },
        { key: "dpad", mask: directions, x: dpad.x, y: dpad.y, side: -1, labelY: sony ? 190 : 268 },
        { key: "select", mask: 0x0020, x: sony ? 343 : 365, y: sony ? 150 : 170, side: 0, labelX: 350, labelY: 52 },
        // The touchpad takes the place of the guide button, whose label then goes below
        { key: "guide", mask: 0x0400, x: 400, y: sony ? 224 : 148, side: 0, labelX: 400, labelY: sony ? 346 : 20 },
        { key: "start", mask: 0x0010, x: sony ? 457 : 435, y: sony ? 150 : 170, side: 0, labelX: 450, labelY: 52 },
        { key: "rt", mask: 0, x: 520, y: 78, side: 1, labelY: 50 },
        { key: "rb", mask: 0x0200, x: 520, y: 112, side: 1, labelY: 96 },
        { key: "face", mask: buttonY, x: 510, y: 162, side: 1, labelY: 142 },
        { key: "face", mask: buttonX, x: 482, y: 190, side: 1, labelY: 234 },
        { key: "face", mask: buttonB, x: 538, y: 190, side: 1, labelY: 188 },
        { key: "face", mask: buttonA, x: 510, y: 218, side: 1, labelY: 280 },
        { key: "stick", mask: 0x0080, x: 458, y: 268, side: 1, labelY: 326 }
    ].concat(sony ? [{ key: "touchpad", mask: 0x100000, x: 400, y: 168, side: 0, labelX: 400, labelY: 20 }] : [])

    // The flag that hotkeys and mouse control see for a real button
    function swappedButton(mask) {
        if (!swapped) return mask
        return mask === buttonA ? buttonB : mask === buttonB ? buttonA :
               mask === buttonX ? buttonY : mask === buttonY ? buttonX : mask
    }
    // What a real button sends to games: a flag, or 0 for nothing
    function sentButton(mask) {
        var sent = buttonMap[sdlButtons.indexOf(mask)] || 0
        return sent === 0 ? swappedButton(mask) : sent < 0 ? 0 : sent
    }
    function buttonName(mask) { return SdlGamepadKeyNavigation.buttonNames(mask, family, false) }
    // The name of a button, with what it sends if that is something else
    function buttonSummary(mask, name) {
        var sent = sentButton(mask)
        return sent === mask ? name : sent === 0 ? qsTr("%1 is off").arg(name) : qsTr("%1 sends %2").arg(name).arg(buttonName(sent))
    }
    // What is printed on the controller
    function printedName(control) {
        if (control.key === "lt") return sony ? "L2" : family === "nintendo" ? "ZL" : "LT"
        if (control.key === "rt") return sony ? "R2" : family === "nintendo" ? "ZR" : "RT"
        if (control.key === "dpad") return qsTr("D-pad")
        if (control.key === "stick") return control.mask === 0x0040 ? qsTr("Left stick") : qsTr("Right stick")
        return buttonName(control.mask)
    }
    function mouseAction(control) {
        if (control.key === "stick") return qsTr("Move pointer")
        if (control.key === "dpad") return qsTr("Scroll")
        switch (swappedButton(control.mask)) {
        case buttonA: return qsTr("Left click")
        case buttonB: return qsTr("Right click")
        case buttonX: return qsTr("Middle click")
        case 0x0100: return qsTr("Back button")
        case 0x0200: return qsTr("Forward button")
        }
        return ""
    }
    function highlighted(control) {
        if (selectedButton) return (selectedButton & control.mask) !== 0
        return hotkey ? (hotkeyButtons & swappedButton(control.mask)) !== 0 : mouseControl && mouseAction(control) !== ""
    }
    function label(control) {
        if (hotkey) return highlighted(control) ? SdlGamepadKeyNavigation.buttonNames(hotkeyButtons & swappedButton(control.mask), family, swapped) : ""
        if (mouseControl) return mouseAction(control)
        var name = printedName(control)
        if (control.mask === 0) return name
        if (control.key === "dpad") {
            for (var direction = 1; direction <= 8; direction *= 2)
                if (sentButton(direction) !== direction) return qsTr("%1 (changed)").arg(name)
            return name
        }
        if (control.key === "stick")
            return sentButton(control.mask) === control.mask ? name : name + "\n" + buttonSummary(control.mask, qsTr("Click"))
        return buttonSummary(control.mask, name)
    }

    Accessible.role: Accessible.Graphic
    Accessible.name: qsTr("Controller picture")

    // Everything that changes the drawing, so that one handler can repaint it
    readonly property string drawingState: [width, height, family, swapped, mouseControl, hotkey, hotkeyButtons, selectedButton, buttonMap].join()
    onDrawingStateChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            var c = getContext("2d")
            c.reset()
            c.scale(picture.unit, picture.unit)
            c.lineWidth = 2
            c.lineJoin = "round"
            c.lineCap = "round"

            function color(on) { return on ? "#9bcfff" : Style.control }
            function circle(x, y, r, on) {
                c.beginPath(); c.arc(x, y, r, 0, Math.PI * 2)
                c.fillStyle = color(on); c.fill()
                c.strokeStyle = on ? "#9bcfff" : Style.disabled; c.stroke()
            }
            function box(x, y, w, h, r, on) {
                c.beginPath(); c.roundedRect(x, y, w, h, r, r)
                c.fillStyle = color(on); c.fill()
                c.strokeStyle = on ? "#9bcfff" : Style.disabled; c.stroke()
            }

            // Triggers and shoulders sit behind the body
            var i, control, on
            for (i = 0; i < picture.controls.length; ++i) {
                control = picture.controls[i]; on = picture.highlighted(control)
                if (control.key === "lt" || control.key === "rt") box(control.x - 32, control.y - 16, 64, 34, 12, on)
                else if (control.key === "lb" || control.key === "rb") box(control.x - 46, control.y - 11, 92, 26, 10, on)
            }

            c.beginPath()
            c.moveTo(290, 122)
            c.bezierCurveTo(330, 114, 350, 128, 400, 128)
            c.bezierCurveTo(450, 128, 470, 114, 510, 122)
            c.bezierCurveTo(566, 130, 588, 220, 602, 300)
            c.bezierCurveTo(612, 372, 556, 388, 524, 342)
            c.bezierCurveTo(504, 314, 490, 312, 460, 312)
            c.lineTo(340, 312)
            c.bezierCurveTo(310, 312, 296, 314, 276, 342)
            c.bezierCurveTo(244, 388, 188, 372, 198, 300)
            c.bezierCurveTo(212, 220, 234, 130, 290, 122)
            c.closePath()
            c.fillStyle = Style.surface; c.fill()
            c.strokeStyle = Style.caption; c.stroke()

            // Lines to the labels go under the buttons
            for (i = 0; i < picture.controls.length; ++i) {
                control = picture.controls[i]
                if (!picture.label(control)) continue
                c.strokeStyle = Style.caption; c.lineWidth = 1.5
                c.beginPath(); c.moveTo(control.x, control.y)
                if (control.side === 0) c.lineTo(control.labelX, control.labelY + (control.labelY < control.y ? 12 : -12))
                else {
                    c.lineTo(400 + control.side * 212, control.labelY)
                    c.lineTo(400 + control.side * 222, control.labelY)
                }
                c.stroke()
            }
            c.lineWidth = 2

            for (i = 0; i < picture.controls.length; ++i) {
                control = picture.controls[i]; on = picture.highlighted(control)
                if (control.key === "stick") { circle(control.x, control.y, 28, false); circle(control.x, control.y, 18, on) }
                else if (control.key === "face") circle(control.x, control.y, 14, on)
                else if (control.key === "touchpad") box(control.x - 44, control.y - 28, 88, 56, 8, on)
                else if (control.key === "guide") circle(control.x, control.y, 11, on)
                else if (control.key === "select" || control.key === "start") circle(control.x, control.y, 7, on)
                else if (control.key === "dpad") {
                    // Up, down, left and right can be highlighted separately
                    var arms = [[0x1, -8, -27, 16, 20], [0x2, -8, 7, 16, 20], [0x4, -27, -8, 20, 16], [0x8, 7, -8, 20, 16]]
                    for (var a = 0; a < arms.length; ++a) {
                        var arm = arms[a]
                        box(control.x + arm[1], control.y + arm[2], arm[3], arm[4], 3,
                            (picture.selectedButton & arm[0]) !== 0 || picture.mouseControl || picture.hotkey && (picture.hotkeyButtons & arm[0]) !== 0)
                    }
                }
            }
        }
    }

    Repeater {
        model: picture.controls
        delegate: ConsoleText {
            objectName: "controllerLabel" + index
            readonly property int side: modelData.side
            text: picture.label(modelData)
            visible: text.length > 0
            role: "secondary"
            color: Style.text
            font.weight: picture.highlighted(modelData) ? Font.DemiBold : Font.Normal
            wrapMode: side === 0 ? Text.NoWrap : Text.Wrap
            width: side === 0 ? implicitWidth : 170 * picture.unit
            horizontalAlignment: side < 0 ? Text.AlignRight : side > 0 ? Text.AlignLeft : Text.AlignHCenter
            x: side < 0 ? 0 : side > 0 ? 630 * picture.unit : modelData.labelX * picture.unit - width / 2
            y: modelData.labelY * picture.unit - height / 2
        }
    }
    // The face button symbols, as printed on the controller
    Repeater {
        model: picture.controls.filter(function(control) { return control.key === "face" })
        delegate: Text {
            readonly property var symbols: ({ 0x1000: "✕", 0x2000: "○", 0x4000: "□", 0x8000: "△" })
            text: picture.sony ? symbols[modelData.mask] : picture.printedName(modelData)
            color: picture.highlighted(modelData) ? Style.background : Style.text
            font.family: "Inter"
            font.pixelSize: Math.round(14 * picture.unit)
            font.weight: Font.DemiBold
            x: modelData.x * picture.unit - width / 2
            y: modelData.y * picture.unit - height / 2
        }
    }
}
