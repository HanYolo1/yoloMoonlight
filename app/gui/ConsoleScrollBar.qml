import QtQuick 2.9
import QtQuick.Controls 2.5
import QtQuick.Window 2.2
import "ConsoleStyle.js" as Style

// Stays visible while there is more to see. Controllers have no pointer to
// reveal a bar that fades out, and the style's own bar is too thin for a TV.
ScrollBar {
    id: control
    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    padding: 0
    implicitWidth: Style.px(6, Window.window)
    background: Item { }
    contentItem: Rectangle {
        implicitWidth: Style.px(6, control.Window.window)
        radius: width / 2
        color: control.pressed || control.hovered ? Style.muted : Style.disabled
    }
}
