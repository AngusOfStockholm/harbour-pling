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

#ifndef CHATCHECKER_H
#define CHATCHECKER_H

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QJsonArray;
class ChatCredentials;

class ChatChecker : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString baseUrl READ baseUrl NOTIFY accountChanged)
    Q_PROPERTY(QString user READ user NOTIFY accountChanged)
    Q_PROPERTY(QString credentialStatus READ credentialStatus NOTIFY credentialStatusChanged)
    Q_PROPERTY(bool sessionActive READ sessionActive NOTIFY sessionChanged)
    Q_PROPERTY(bool canForget READ canForget NOTIFY sessionChanged)
    Q_PROPERTY(int lastSeenId READ lastSeenId NOTIFY lastSeenIdChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int unreadChats READ unreadChats NOTIFY activityChanged)
    Q_PROPERTY(QString lastCheckTime READ lastCheckTime NOTIFY activityChanged)
    Q_PROPERTY(QString lastIncomingTime READ lastIncomingTime NOTIFY activityChanged)
    Q_PROPERTY(bool retrying READ retrying NOTIFY activityChanged)
    Q_PROPERTY(QString lastFailure READ lastFailure NOTIFY activityChanged)
    Q_PROPERTY(QString linkStatus READ linkStatus NOTIFY activityChanged)

public:
    explicit ChatChecker(QObject *parent = nullptr);

    QString baseUrl() const { return m_baseUrl; }
    QString user() const { return m_user; }
    QString credentialStatus() const { return m_credentialStatus; }
    bool sessionActive() const { return m_sessionActive; }
    bool canForget() const;
    int lastSeenId() const { return m_lastSeenId; }
    QString status() const { return m_status; }
    bool loggedIn() const { return m_loggedIn; }
    bool busy() const { return m_busy; }
    int unreadChats() const { return m_unreadChats; }
    QString lastCheckTime() const;
    QString lastIncomingTime() const;
    bool retrying() const { return m_retrySeconds > 0; }
    int retryDelaySeconds() const { return m_retrySeconds; }
    QString lastFailure() const { return m_lastFailure; }
    QString linkStatus() const { return m_linkStatus; }

    void startSession();
    void notificationPresented(const QString &eventId);
    void checkWhenDue(bool recoveryHint = false);
    bool signIn(const QString &server, const QString &user, const QString &password);
    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void resetSession();
    Q_INVOKABLE bool isChatUrl(const QUrl &url) const;
    Q_INVOKABLE QString viewerStartUrl() const;
    Q_INVOKABLE void viewerOpened();
    Q_INVOKABLE void viewerNeedsLogin();

signals:
    void accountChanged();
    void credentialStatusChanged();
    void sessionChanged();
    void sessionEnded();
    void lastSeenIdChanged();
    void statusChanged();
    void loggedInChanged();
    void busyChanged();
    void activityChanged();

    void notifyRequested(const QString &eventId, const QString &summaryText,
                         const QString &bodyText, const QString &recipient, bool playSound);
private:
    void setStatus(const QString &value);
    void setCredentialStatus(const QString &value);
    void setLoggedIn(bool value);
    void setBusy(bool value);
    void loadPosition(bool upgrade = false);
    bool matchesStoredAccount() const;
    void setLastSeenId(int value);
    void beginLogin();
    void postLogin(const QString &password);
    void handleLoginReply(QNetworkReply *reply);
    void finishLogin();
    void clearActivity();
    void requireSignIn(const QString &message);
    void retryLater(const QString &message, bool networkFailure = false);
    void retryRequest(QNetworkReply *reply, int status);
    void prepareNetwork();
    void watchRequest(QNetworkReply *reply);
    void poll();
    void handlePollReply(QNetworkReply *reply);
    bool publishAlerts(const QJsonArray &alerts, int throughId);

    QSettings m_settings;
    ChatCredentials *m_credentials;
    QNetworkAccessManager *m_network;
    QPointer<QNetworkReply> m_request;

    QString m_baseUrl;
    QString m_user;
    QString m_pendingPassword;
    QString m_positionKey;
    int m_lastSeenId = 0;
    bool m_hasPosition = false;
    QString m_status;
    QString m_credentialStatus;
    // Includes retrying a first sign-in and renewing an expired session.
    bool m_sessionActive = false;
    bool m_loggedIn = false;
    bool m_busy = false;
    bool m_renewing = false;
    qint64 m_requestStartedMs = -1;
    qint64 m_retryAtMs = 0;
    bool m_refreshNetwork = false;
    int m_retrySeconds = 0;
    QString m_lastFailure;
    int m_unreadChats = -1;
    QDateTime m_lastCheck;
    QDateTime m_lastIncoming;
    QString m_linkStatus;
    QString m_waitingForPublication;
};

#endif // CHATCHECKER_H
