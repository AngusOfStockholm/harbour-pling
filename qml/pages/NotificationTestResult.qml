import QtQuick 2.0
import Sailfish.Silica 1.0

// Show the destination in the current page. Leave both the attached settings
// and any existing WebView in place, including the text of an unsent draft.
Column {
    readonly property bool hasTest: notificationActivation.testLabel.length > 0

    visible: hasTest
    anchors.centerIn: parent
    width: parent.width - 2 * Theme.horizontalPageMargin
    spacing: Theme.paddingMedium
    onVisibleChanged: {
        if (visible) {
            forceActiveFocus()
            Qt.inputMethod.hide()
        }
    }

    Label {
        width: parent.width
        text: qsTr("Notification opened")
        horizontalAlignment: Text.AlignHCenter
    }
    Label {
        width: parent.width
        text: notificationActivation.testLabel
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Theme.fontSizeExtraLarge * 2
        color: Theme.highlightColor
    }
    Label {
        width: parent.width
        text: qsTr("Test code %1").arg(notificationActivation.testCode)
        horizontalAlignment: Text.AlignHCenter
    }
    Label {
        width: parent.width
        text: qsTr("Test taps this run · %1").arg(notificationActivation.testCount)
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: Theme.fontSizeSmall
        color: Theme.secondaryColor
    }
    Button {
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("Back to Pling")
        onClicked: notificationActivation.dismissTest()
    }
}
