/*
CORE RULE:
Every piece of logic has one clear owner. No duplication.

LAYERS:
- UI: Presentation only
- App: Orchestration / Coordination
- Logic: Business rules / Calculations
- Integration: Device / SFOS APIs (Sailjail compliant)
- Persistence: Storage / Serialization

RULES:
- Simplicity: Prefer explicit, readable code over abstractions
- Stability: Preserve behavior; modify over rewrite; no silent failures
- Platform: Design for failure/limits; background tasks are unreliable
- IDE: New files must be added in a project-aware, build-aware way (Qt Creator)

MANDATORY DRY-RUN (Pre-Code):
- Visibility: Seen (pasted) vs Inferred (not seen)
- Size: Micro / Scoped / Structural
- Placement: File path + exact anchor point
- Layers: Affected layer(s)

FILE & CONTEXT RULE:
- Always name the file when referring to code
- No floating code - all code must have explicit placement
- Provide enough surrounding context to make changes unambiguous
- If code is not pasted, it is not known - do not assume or invent structure
- If unsure, ask instead of guessing
*/

import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    id: page
    property var plingWindow
    property var chatPage
    readonly property bool setup: !chatChecker.sessionActive
    readonly property real labelWidth: width - 2 * Theme.horizontalPageMargin

    allowedOrientations: Orientation.All

    RemorsePopup { id: remorse }

    NotificationTestResult { id: testResult }

    SilicaFlickable {
        anchors.fill: parent
        visible: !testResult.hasTest
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                text: qsTr("Reset D2D cursor")
                enabled: !d2dSource.busy
                onClicked: d2dSource.resetCursor()
            }
            MenuItem {
                text: qsTr("Send test notification")
                onClicked: page.plingWindow.publishNotification("test", "", qsTr("Pling"),
                                                                qsTr("Manual test notification"), "", "", true)
            }
            MenuItem {
                text: qsTr("Reload chat")
                visible: chatChecker.loggedIn && page.chatPage.chatRequested
                onClicked: remorse.execute(qsTr("Reload chat and discard draft"), function() {
                    page.chatPage.reloadChat()
                })
            }
            MenuItem {
                text: pollingCoordinator.pollingActive ? qsTr("Stop polling") : qsTr("Start polling")
                onClicked: {
                    if (pollingCoordinator.pollingActive)
                        pollingCoordinator.stopPolling()
                    else
                        pollingCoordinator.startPolling()
                }
            }
            MenuItem {
                text: qsTr("Check now")
                onClicked: pollingCoordinator.checkNow()
            }
        }

        Column {
            id: column
            width: page.width
            spacing: Theme.paddingMedium

            PageHeader { title: qsTr("Pling settings") }

            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: page.setup ? qsTr("Sign in to check all your Chattifnatt conversations.")
                                 : qsTr("%1 on %2").arg(chatChecker.user).arg(chatChecker.baseUrl)
                textFormat: Text.PlainText
                color: Theme.highlightColor
                wrapMode: Text.Wrap
            }

            TextField {
                id: baseUrlField
                visible: page.setup
                width: parent.width
                label: qsTr("HTTPS server")
                placeholderText: label
                text: chatChecker.baseUrl
                inputMethodHints: Qt.ImhUrlCharactersOnly
            }
            TextField {
                id: userField
                visible: page.setup
                width: parent.width
                label: qsTr("Username")
                placeholderText: label
                text: chatChecker.user
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            }
            TextField {
                id: passwordField
                visible: page.setup
                width: parent.width
                label: qsTr("Password")
                placeholderText: label
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: page.setup
                enabled: !chatChecker.busy
                text: qsTr("Sign in and check")
                onClicked: {
                    if (pollingCoordinator.signIn(baseUrlField.text, userField.text, passwordField.text)) {
                        passwordField.text = ""
                        page.forceActiveFocus()
                    }
                }
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: chatChecker.status
                wrapMode: Text.Wrap
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                visible: text.length > 0
                text: chatChecker.credentialStatus
                color: Theme.secondaryColor
                wrapMode: Text.Wrap
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: chatChecker.loggedIn
                text: qsTr("Open chat")
                onClicked: pageStack.navigateBack()
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                visible: chatChecker.loggedIn
                text: qsTr("Swipe left from chat for settings. If Chattifnatt asks you to sign in, use the same account.")
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: chatChecker.sessionActive || chatChecker.canForget
                text: chatChecker.loggedIn ? qsTr("Sign out") : qsTr("Forget sign-in")
                onClicked: remorse.execute(qsTr("Signed out and forgot saved sign-in"), function() {
                    passwordField.text = ""
                    if (notificationActivation.messageKey)
                        notificationActivation.finishMessage(notificationActivation.messageKey)
                    chatChecker.resetSession()
                })
            }

            SectionHeader { text: qsTr("Notifications") }

            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                visible: notificationActivation.available && text.length > 0
                text: chatChecker.linkStatus
                color: Theme.secondaryColor
                wrapMode: Text.Wrap
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: !pollingCoordinator.pollingActive ? qsTr("Polling stopped")
                      : chatChecker.retrying ? qsTr("Retrying chat checks")
                      : qsTr("Polling every 10 seconds")
                wrapMode: Text.Wrap
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                visible: chatChecker.sessionActive && chatChecker.lastFailure.length > 0
                text: qsTr("Last failed check on %1").arg(chatChecker.lastFailure)
                textFormat: Text.PlainText
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: qsTr("Last message ID checked: %1").arg(chatChecker.lastSeenId)
                wrapMode: Text.Wrap
            }
            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: qsTr("Last notification: %1").arg(page.plingWindow.lastNotifyEvent)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }

            Label {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                text: notificationActivation.available
                      ? qsTr("Test notification links. Send both, then open A first in Events.")
                      : qsTr("Notification links unavailable. Pling could not register with D-Bus.")
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.Wrap
            }
            Row {
                x: Theme.horizontalPageMargin
                width: page.labelWidth
                spacing: Theme.paddingMedium
                visible: notificationActivation.available
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: qsTr("Send A")
                    onClicked: page.plingWindow.sendLinkTest("A")
                }
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: qsTr("Send B")
                    onClicked: page.plingWindow.sendLinkTest("B")
                }
            }

            SectionHeader {
                text: qsTr("D2D")
            }

            TextSwitch {
                text: qsTr("Enable D2D notifications")
                checked: d2dSource.enabled
                onCheckedChanged: d2dSource.enabled = checked
            }

            TextField {
                width: parent.width
                label: qsTr("D2D Relay base URL")
                text: d2dSource.baseUrl
                EnterKey.onClicked: focus = false
                onActiveFocusChanged: {
                    if (!activeFocus && text !== d2dSource.baseUrl)
                        d2dSource.baseUrl = text
                }
            }

            TextField {
                width: parent.width
                label: qsTr("D2D bearer token (not saved)")
                echoMode: TextInput.Password
                text: d2dSource.token
                onTextChanged: d2dSource.token = text
            }

            Label {
                x: Theme.horizontalPageMargin
                width: page.width - 2 * Theme.horizontalPageMargin
                text: qsTr("D2D cursor: %1").arg(d2dSource.cursor.length > 0
                                                  ? d2dSource.cursor : qsTr("not established"))
                wrapMode: Text.Wrap
            }

            Label {
                x: Theme.horizontalPageMargin
                width: page.width - 2 * Theme.horizontalPageMargin
                text: qsTr("D2D status: %1").arg(d2dSource.status)
                wrapMode: Text.Wrap
            }
        }
        VerticalScrollDecorator {}
    }
}
