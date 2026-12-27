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
import Nemo.Notifications 1.0
import "pages"

ApplicationWindow {
    id: appWindow

    initialPage: Component { ChatPage { plingWindow: appWindow } }
    cover: Qt.resolvedUrl("cover/CoverPage.qml")
    allowedOrientations: Orientation.All

    property string lastNotifyEvent: qsTr("None yet")

    function sendLinkTest(label) {
        var key = notificationActivation.prepareTest(label)
        if (!key) {
            lastNotifyEvent = qsTr("Could not save a test destination")
            return
        }
        var title = qsTr("Pling test %1").arg(label)
        var body = qsTr("Open test %1 · %2").arg(label).arg(notificationActivation.codeFor(key))
        if (!publishNotification("linkTest", key, title, body, "", "", true))
            notificationActivation.cancelTest(key)
    }

    // Notifications outlive page changes. Neither page has to be visible to ping.
    function publishNotification(source, eventId, summaryText, bodyText, targetUrl, recipient, playSound) {
        var key = ""
        if (source === "chat" && recipient && notificationActivation.available) {
            key = notificationActivation.prepareMessage(chatChecker.baseUrl, chatChecker.user,
                                                         eventId, recipient)
            if (!key) {
                lastNotifyEvent = qsTr("Could not save chat notification")
                pollingCoordinator.notificationPresentationFailed(source, eventId)
                return false
            }
        }
        var alert = notificationComponent.createObject(appWindow, {
            "summary": summaryText,
            "body": bodyText,
            "targetUrl": targetUrl
        })
        if (alert) {
            try {
                if (key || source === "linkTest") {
                    alert.previewSummary = summaryText
                    alert.previewBody = bodyText
                    alert.remoteActions = notificationActivation.actionsFor(key || eventId)
                }
                if (playSound === false) {
                    // Keep additional entries in Events without requesting another ping.
                    alert.category = ""
                    alert.soundName = ""
                }
                alert.publish()
                if (alert.replacesId > 0) {
                    lastNotifyEvent = summaryText + " · " + bodyText
                    pollingCoordinator.notificationPresented(source, eventId)
                    return true
                }
            } catch (error) {
                // Report failure to the source without logging message contents.
            }
            alert.destroy()
        }
        if (key)
            notificationActivation.finishMessage(key)
        lastNotifyEvent = qsTr("Could not publish notification")
        pollingCoordinator.notificationPresentationFailed(source, eventId)
        return false
    }

    Component {
        id: notificationComponent

        Notification {
            property string targetUrl: ""

            appName: "Pling"
            category: "x-nemo.messaging.im"
            soundName: "message-new-instant"

            onClicked: {
                if (targetUrl.indexOf("https://") === 0)
                    Qt.openUrlExternally(targetUrl)
            }
            onClosed: destroy()
        }
    }

    Connections {
        target: pollingCoordinator
        onNotifyRequested: appWindow.publishNotification(source, eventId, summaryText, bodyText,
                                                          targetUrl, recipient, playSound)
    }

    Connections {
        target: chatChecker
        onSessionEnded: appWindow.lastNotifyEvent = qsTr("None yet")
    }
}
