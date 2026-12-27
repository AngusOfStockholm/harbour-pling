import QtQuick 2.0
import Sailfish.Silica 1.0

CoverBackground {
    id: cover

    readonly property bool checked: chatChecker.lastCheckTime.length > 0
    readonly property bool current: chatChecker.loggedIn && pollingCoordinator.pollingActive
                                    && !chatChecker.retrying && checked
    readonly property bool showCount: current && chatChecker.unreadChats > 0
    readonly property real textSize: Math.max(1, Math.min(Theme.fontSizeMedium, height * 0.11))

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.paddingLarge
        spacing: Math.min(Theme.paddingSmall, cover.height * 0.018)

        Label {
            width: parent.width
            text: qsTr("Pling")
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: cover.textSize
        }

        Label {
            width: parent.width
            visible: cover.showCount
            text: chatChecker.unreadChats
            color: Theme.highlightColor
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Math.max(1, Math.min(cover.height * 0.21, Theme.fontSizeExtraLarge * 1.5))
            fontSizeMode: Text.HorizontalFit
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: cover.textSize
            color: cover.showCount || chatChecker.retrying ? Theme.highlightColor : Theme.primaryColor
            fontSizeMode: Text.HorizontalFit
            text: !chatChecker.sessionActive ? qsTr("Signed out")
                : !pollingCoordinator.pollingActive ? qsTr("Polling paused")
                : chatChecker.retrying ? qsTr("Retrying…")
                : !chatChecker.loggedIn ? qsTr("Signing in…")
                : !cover.checked ? qsTr("First check…")
                : chatChecker.unreadChats < 0 ? qsTr("Polling active")
                : chatChecker.unreadChats === 0 ? qsTr("No unread chats")
                : chatChecker.unreadChats === 1 ? qsTr("unread chat") : qsTr("unread chats")
        }

        Label {
            width: parent.width
            visible: cover.checked
            text: qsTr("Checked %1").arg(chatChecker.lastCheckTime)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: cover.textSize
            fontSizeMode: Text.HorizontalFit
        }

        Label {
            width: parent.width
            visible: chatChecker.lastIncomingTime.length > 0
            text: qsTr("Received %1").arg(chatChecker.lastIncomingTime)
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: cover.textSize
            fontSizeMode: Text.HorizontalFit
        }
    }
}
