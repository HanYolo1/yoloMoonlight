import QtQuick 2.0
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import "ConsoleStyle.js" as Style
import "PopupFocus.js" as PopupFocus

import ComputerManager 1.0

Item {
    function onSearchingComputer() {
        stageLabel.text = qsTr("Establishing connection to PC...")
    }

    function onPairing(pcName, pin) {
        stageLabel.text = qsTr("Pairing... Please enter '%1' on %2.").arg(pin).arg(pcName)
    }

    function onFailed(message) {
        stageIndicator.visible = false
        errorDialog.text = message
        errorDialog.open()
    }

    function onSuccess(appName) {
        stageIndicator.visible = false
        pairCompleteDialog.open()
    }

    // Allow user to back out of pairing
    Keys.onEscapePressed: {
        if (!PopupFocus.rejectTopModal()) Qt.quit()
    }
    Keys.onBackPressed: {
        if (!PopupFocus.rejectTopModal()) Qt.quit()
    }
    Keys.onCancelPressed: {
        if (!PopupFocus.rejectTopModal()) Qt.quit()
    }

    StackView.onActivated: {
        if (!launcher.isExecuted()) {
            toolBar.visible = false

            launcher.searchingComputer.connect(onSearchingComputer)
            launcher.pairing.connect(onPairing)
            launcher.failed.connect(onFailed)
            launcher.success.connect(onSuccess)
            launcher.execute(ComputerManager)
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: Style.px(16, Window.window)
        id: stageIndicator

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
            Qt.quit();
        }
    }

    NavigableMessageDialog {
        id: pairCompleteDialog
        closePolicy: Popup.CloseOnEscape

        text:qsTr("Pairing completed successfully")
        standardButtons: Dialog.Ok
        onClosed: {
            Qt.quit()
        }
    }
}
