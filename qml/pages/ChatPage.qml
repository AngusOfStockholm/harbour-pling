import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.WebView 1.0

WebViewPage {
    id: page

    property var plingWindow
    property var settingsPage
    readonly property bool canOpenChat: status === PageStatus.Active
                                        && Qt.application.state === Qt.ApplicationActive
                                        && !testResult.hasTest
                                        && chatChecker.loggedIn
    property bool chatRequested: false
    property bool hadConversation: false
    property bool showingLogin: false
    property bool reloadPending: false
    property string viewerProblem: ""

    allowedOrientations: Orientation.All

    onStatusChanged: {
        if (status === PageStatus.Active && !settingsPage) {
            settingsPage = pageStack.pushAttached(Qt.resolvedUrl("FirstPage.qml"),
                                                  { "plingWindow": plingWindow,
                                                    "chatPage": page })
        }
    }

    // A background launch can poll without opening a page that changes read state.
    // Keep this instance and any unsent draft when settings or the cover is shown.
    onCanOpenChatChanged: {
        if (!canOpenChat)
            return
        if (reloadPending)
            reloadChat()
        else
            chatRequested = true
    }

    function closeViewer() {
        chatRequested = false
        hadConversation = false
        showingLogin = false
        reloadPending = false
        viewerProblem = ""
    }

    function reloadChat() {
        if (!canOpenChat) {
            reloadPending = true
            return
        }
        // A fresh view retries even when the failed URL is still current.
        closeViewer()
        chatRequested = true
    }

    Connections {
        target: chatChecker
        onSessionEnded: page.closeViewer()
    }

    NotificationTestResult { id: testResult }

    Label {
        id: loginHint
        x: Theme.horizontalPageMargin
        y: Theme.paddingMedium
        width: parent.width - 2 * x
        visible: page.showingLogin && viewer.visible
        text: qsTr("Use the same account as Pling (%1)").arg(chatChecker.user)
        textFormat: Text.PlainText
        font.pixelSize: Theme.fontSizeSmall
        wrapMode: Text.Wrap
    }

    Loader {
        id: viewer
        anchors.fill: parent
        anchors.topMargin: loginHint.visible ? loginHint.height + 2 * Theme.paddingMedium : 0
        active: page.chatRequested
        visible: active && !testResult.hasTest && !page.viewerProblem && status !== Loader.Error

        sourceComponent: Component {
            WebView {
                id: chat
                webViewPage: page
                // A notification result can hide the viewer on an otherwise active page.
                active: page.canOpenChat && viewer.visible
                readonly property bool pageLoaded: loaded

                Component.onCompleted: {
                    // Set this before the first request, including the login form.
                    if (typeof chat.httpUserAgent === "string")
                        chat.httpUserAgent = (chat.httpUserAgent || "Mozilla/5.0 (Mobile; Sailfish OS)")
                                + " harbour-pling/0.1"
                    chat.url = chatChecker.viewerStartUrl()
                }

                onLinkClicked: {
                    if (!chatChecker.isChatUrl(url) && /^https?:\/\//i.test(url)) {
                        stop()
                        Qt.openUrlExternally(url)
                    }
                }

                onUrlChanged: {
                    var location = chat.url.toString()
                    if (!location || location === "about:blank")
                        return
                    if (!chatChecker.isChatUrl(chat.url)) {
                        page.viewerProblem = location.indexOf("about:") === 0
                                ? qsTr("Could not load Chattifnatt.")
                                : qsTr("This link leads outside Chattifnatt.")
                        stop()
                    }
                }

                onPageLoadedChanged: {
                    if (!pageLoaded || !chatChecker.isChatUrl(chat.url))
                        return
                    var path = chat.url.toString().split(/[?#]/)[0]
                    page.showingLogin = path === chatChecker.baseUrl + "/login"
                    if (path === chatChecker.baseUrl + "/") {
                        page.hadConversation = true
                        chatChecker.viewerOpened()
                    } else if (page.showingLogin) {
                        chatChecker.viewerNeedsLogin()
                        if (page.hadConversation)
                            chatChecker.resetSession()
                    }
                }
            }
        }
    }

    // Cover a stalled first page load, never interrupt a photo upload or a draft.
    Timer {
        interval: 30000
        running: page.canOpenChat && viewer.visible && !page.hadConversation
                 && !page.showingLogin && viewer.item && !viewer.item.loaded
        onTriggered: {
            page.viewerProblem = qsTr("Could not load Chattifnatt.")
            viewer.item.stop()
        }
    }

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.horizontalPageMargin
        spacing: Theme.paddingLarge
        visible: !testResult.hasTest && !viewer.visible

        Label {
            width: parent.width
            text: qsTr("Chattifnatt")
            font.pixelSize: Theme.fontSizeExtraLarge
            horizontalAlignment: Text.AlignHCenter
            color: Theme.highlightColor
        }
        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            running: parent.visible && chatChecker.busy
            visible: running
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: page.viewerProblem ? page.viewerProblem
                : viewer.status === Loader.Error ? qsTr("Could not start the chat viewer.")
                : chatChecker.status
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: viewer.active
            enabled: page.canOpenChat
            text: qsTr("Retry")
            onClicked: page.reloadChat()
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            enabled: !!page.settingsPage
            text: qsTr("Pling settings")
            onClicked: pageStack.navigateForward()
        }
    }
}
