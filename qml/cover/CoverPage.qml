import QtQuick 2.0
import Sailfish.Silica 1.0

CoverBackground {
    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.paddingSmall
        spacing: Theme.paddingMedium

        Label {
            width: parent.width
            text: qsTr("Pling")
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSizeLarge
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.Wrap
            text: !chatChecker.sessionActive ? qsTr("Signed out")
                : !pollingCoordinator.pollingActive ? qsTr("Polling stopped")
                : chatChecker.loggedIn ? qsTr("Checking chats") : qsTr("Signing in…")
        }
    }
}
