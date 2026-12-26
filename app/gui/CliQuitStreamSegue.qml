import QtQuick 2.0
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import "ConsoleStyle.js" as Style

import ComputerManager 1.0
import Session 1.0

Item {
    function onSearchingComputer() {
        stageLabel.text = qsTr("Establishing connection to PC...")
    }

    function onQuittingApp() {
        stageLabel.text = qsTr("Quitting app...")
    }

    function onFailure(message) {
        errorDialog.text = message
        errorDialog.open()
    }

    StackView.onActivated: {
        if (!launcher.isExecuted()) {
            toolBar.visible = false
            launcher.searchingComputer.connect(onSearchingComputer)
            launcher.quittingApp.connect(onQuittingApp)
            launcher.failed.connect(onFailure)
            launcher.execute(ComputerManager)
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: Style.px(16, Window.window)

        BusyIndicator {
            id: stageSpinner
            running: visible
            width: Style.px(48, Window.window); height: width
        }

        ConsoleText {
            id: stageLabel
            height: Math.max(implicitHeight, stageSpinner.height)
            role: "heading"
            width: Math.min(implicitWidth, Window.window ? Window.window.width * 0.8 : implicitWidth)
            verticalAlignment: Text.AlignVCenter

            wrapMode: Text.Wrap
        }
    }

    ErrorMessageDialog {
        id: errorDialog

        onClosed: {
            Qt.quit()
        }
    }
}
