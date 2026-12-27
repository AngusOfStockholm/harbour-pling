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
    property string firstUrl: ""
    property string openingKey: ""
    property string checkingKey: ""
    property string choice: ""
    property bool returnFromSettings: false
    readonly property bool canReturn: returnFromSettings && chatChecker.loggedIn
                                      && Qt.application.state === Qt.ApplicationActive
                                      && !!settingsPage && settingsPage.status === PageStatus.Active
                                      && !pageStack.busy && !testResult.hasTest

    allowedOrientations: Orientation.All

    onCanReturnChanged: {
        if (canReturn) {
            returnFromSettings = false
            pageStack.navigateBack()
        }
    }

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
        returnFromSettings = false
        if (reloadPending)
            reloadChat()
        else if (notificationActivation.messageKey)
            openPending(false)
        else
            chatRequested = true
    }

    function decide(key, safe) {
        if (checkingKey !== key || notificationActivation.messageKey !== key)
            return
        checkingKey = ""
        if (!canOpenChat)
            return
        if (safe)
            openPending(true)
        else
            choice = "draft"
    }

    function openPending(approved) {
        var key = notificationActivation.messageKey
        if (!key || !canOpenChat || openingKey === key || checkingKey || choice)
            return
        var login = chatChecker.viewerStartUrl() === chatChecker.baseUrl + "/login"
        var address = notificationActivation.messageUrl(chatChecker.baseUrl, chatChecker.user, login)
        if (!address) {
            choice = "account"
            return
        }

        // Ask only whether navigation is safe. Never transfer draft text or credentials.
        var web = viewer.item
        if (web && !approved) {
            if (!web.loaded || !chatChecker.isChatUrl(web.url)) {
                choice = "draft"
                return
            }
            checkingKey = key
            var before = web.url.toString()
            try {
                web.runJavaScript("return !!window.PlingViewer && !window.PlingViewer.hasDraft()",
                    function (clear) {
                        if (page.checkingKey !== key || !web || web !== viewer.item)
                            return
                        page.decide(key, clear === true && web.loaded
                                    && web.url.toString() === before)
                    },
                    function () { page.decide(key, false) })
            } catch (error) {
                decide(key, false)
            }
            return
        }
        openingKey = key
        viewerProblem = ""
        showingLogin = false
        if (web) {
            if (web.url.toString() === address)
                web.reload()
            else
                web.url = address
        } else {
            firstUrl = address
            chatRequested = true
        }
    }

    onChoiceChanged: {
        if (choice) {
            forceActiveFocus()
            Qt.inputMethod.hide()
        }
    }

    Timer {
        interval: 3000
        running: page.checkingKey.length > 0
        onTriggered: page.decide(page.checkingKey, false)
    }

    Connections {
        target: notificationActivation
        onMessageChanged: {
            page.checkingKey = ""
            page.openingKey = ""
            page.choice = ""
            page.returnFromSettings = !!notificationActivation.messageKey && !page.canOpenChat
            if (notificationActivation.messageKey)
                page.openPending(false)
        }
    }

    function closeViewer() {
        chatRequested = false
        firstUrl = ""
        openingKey = ""
        checkingKey = ""
        choice = ""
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
        if (notificationActivation.messageKey)
            openPending(true)
        else
            chatRequested = true
    }

    Connections {
        target: chatChecker
        onSessionEnded: page.closeViewer()
        onLoggedInChanged: {
            if (chatChecker.loggedIn && notificationActivation.messageKey && !page.canOpenChat)
                page.returnFromSettings = true
        }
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
        visible: active && !testResult.hasTest && !page.choice && !page.viewerProblem && status !== Loader.Error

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
                    chat.url = page.firstUrl || chatChecker.viewerStartUrl()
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
                    if (page.openingKey && chat.url.toString() ===
                            notificationActivation.messageUrl(chatChecker.baseUrl, chatChecker.user, false)) {
                        page.hadConversation = true
                        chatChecker.viewerOpened()
                        notificationActivation.finishMessage(page.openingKey)
                    } else if (path === chatChecker.baseUrl + "/") {
                        page.hadConversation = true
                        chatChecker.viewerOpened()
                    } else if (page.showingLogin) {
                        chatChecker.viewerNeedsLogin()
                        if (page.hadConversation && !page.openingKey)
                            chatChecker.resetSession()
                    }
                }
            }
        }
    }

    // Cover a stalled first page load, never interrupt a photo upload or a draft.
    Timer {
        interval: 30000
        running: page.canOpenChat && viewer.visible && (!page.hadConversation || !!page.openingKey)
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
            running: parent.visible && !page.choice && chatChecker.busy
            visible: running
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: page.choice === "draft" ? qsTr("Opening this message will leave the current page. Any unsent text, photo or edits will be lost.")
                : page.choice === "account" ? qsTr("This notification belongs to a different account or server.")
                : page.viewerProblem ? page.viewerProblem
                : viewer.status === Loader.Error ? qsTr("Could not start the chat viewer.")
                : notificationActivation.messageKey && !chatChecker.sessionActive
                  ? qsTr("Sign in to Pling to open this message.")
                : chatChecker.status
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !!page.choice
            text: viewer.active ? qsTr("Stay here") : qsTr("Open chats")
            onClicked: {
                notificationActivation.finishMessage(notificationActivation.messageKey)
                if (!viewer.active && page.canOpenChat)
                    page.chatRequested = true
            }
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.choice === "draft"
            text: qsTr("Discard and open")
            onClicked: {
                page.choice = ""
                page.openPending(true)
            }
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !page.choice && (viewer.active || (!!notificationActivation.messageKey && chatChecker.retrying))
            enabled: page.canOpenChat
                     || (chatChecker.sessionActive && chatChecker.retrying && !chatChecker.busy)
            text: qsTr("Retry")
            onClicked: {
                if (page.canOpenChat)
                    page.reloadChat()
                else
                    chatChecker.checkNow()
            }
        }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !page.choice
            enabled: !!page.settingsPage
            text: qsTr("Pling settings")
            onClicked: pageStack.navigateForward()
        }
    }
}
