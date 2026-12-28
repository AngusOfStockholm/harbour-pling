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

#include "chatchecker.h"
#include "chatcredentials.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <time.h>

namespace {

const QString defaultServer = QStringLiteral("https://chat.dotdot.se");

QString serverOrigin(const QUrl &url)
{
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty()
            || !url.userInfo().isEmpty() || url.port() == 0)
        return QString();

    QUrl origin;
    origin.setScheme("https");
    origin.setHost(url.host());
    if (url.port(443) != 443)
        origin.setPort(url.port());
    return origin.toString(QUrl::FullyEncoded);
}

QString configuredServer(const QString &input)
{
    const QUrl url(input.trimmed(), QUrl::StrictMode);
    if ((!url.path().isEmpty() && url.path() != "/") || url.hasQuery() || url.hasFragment())
        return QString();
    return serverOrigin(url);
}

QNetworkRequest requestFor(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    // Relay's 303 is the end of native login. Following it would open and read chats.
#if QT_VERSION >= QT_VERSION_CHECK(5, 9, 0)
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
#endif
    return request;
}

const int requestTimeoutMs = 30000;

// QElapsedTimer on the Jolla stops advancing during system suspend.
qint64 elapsedIncludingSleepMs()
{
#ifdef CLOCK_BOOTTIME
    struct timespec now;
    if (clock_gettime(CLOCK_BOOTTIME, &now) == 0)
        return qint64(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
#endif
    return QDateTime::currentMSecsSinceEpoch();
}

bool temporaryFailure(int status, QNetworkReply *reply)
{
    return status == 408 || status == 429 || status >= 500
            || (reply->error() != QNetworkReply::SslHandshakeFailedError
                && (status == 0 || (status < 400 && reply->error() != QNetworkReply::NoError)));
}

// Relay supplies read state per conversation, independent of the alert cursor.
// A missing or incomplete list cannot establish that everything has been read.
int countUnreadChats(const QJsonArray &chats)
{
    int count = 0;
    bool hasChats = false;
    for (const QJsonValue &item : chats) {
        const QJsonObject chat = item.toObject();
        const QString slug = chat.value("slug").toString();
        if (slug.isEmpty())
            return -1;
        if (slug == "masterchatt")
            continue;
        const QJsonValue unread = chat.value("has_unread");
        const int flag = unread.isBool() ? int(unread.toBool()) : unread.toInt(-1);
        if (flag != 0 && flag != 1)
            return -1;
        hasChats = true;
        count += flag;
    }
    return hasChats ? count : -1;
}

QString activityTime(const QDateTime &when)
{
    if (!when.isValid())
        return QString();
    if (when.date() != QDate::currentDate())
        return QLocale().toString(when.date(), "d MMM");
    return QLocale().toString(when.time(), QLocale::ShortFormat);
}

bool validAlerts(const QJsonArray &alerts, int afterId, int throughId)
{
    static const QRegularExpression recipientFormat(QStringLiteral("^[a-f0-9]{32}$"));
    QSet<QString> chats;
    QSet<int> ids;
    for (const QJsonValue &value : alerts) {
        const QJsonObject alert = value.toObject();
        const int id = alert.value("message_id").toInt();
        const QString chat = alert.value("chat").toString();
        if (id <= afterId || id > throughId || ids.contains(id)
                || chat.isEmpty() || chat == "masterchatt" || chats.contains(chat)
                || alert.value("title").toString().isEmpty()
                || alert.value("sender").toString().isEmpty()
                || !alert.value("preview").isString() || alert.value("count").toInt() < 1
                || !recipientFormat.match(alert.value("recipient").toString()).hasMatch())
            return false;
        ids.insert(id);
        chats.insert(chat);
    }
    return true;
}

}

ChatChecker::ChatChecker(QObject *parent)
    : QObject(parent)
    , m_settings("harbour-pling", "harbour-pling")
    , m_credentials(new ChatCredentials(this))
    , m_network(new QNetworkAccessManager(this))
{
    m_settings.beginGroup("ChatChecker");
    m_baseUrl = configuredServer(m_settings.value("baseUrl", defaultServer).toString());
    m_user = m_settings.value("user").toString();
    loadPosition(true);
    // Older versions saved the server on every keystroke. Do not silently send
    // that unbound password to a custom host. A manual sign-in can confirm it.
    const bool legacy = m_baseUrl == defaultServer && !m_settings.value("password").toString().isEmpty();
    const bool stored = !m_settings.value("secretId").toString().isEmpty();
    m_sessionActive = !m_baseUrl.isEmpty() && !m_user.isEmpty()
            && m_settings.value("autoLogin", legacy).toBool() && (legacy || stored);
    m_status = m_sessionActive ? tr("Ready to sign in") : tr("Sign in required");
    if (m_baseUrl.isEmpty())
        m_status = tr("Check your HTTPS server address");

    connect(m_credentials, &ChatCredentials::loaded, this,
            [this](const QString &server, const QString &user, const QString &password) {
        if (!m_sessionActive) {
            setBusy(false);
            return;
        }
        if (server != m_baseUrl || user != m_user || password.isEmpty()) {
            requireSignIn(tr("Saved account changed. Sign in again."));
            return;
        }
        setCredentialStatus(tr("Sign-in saved in Sailfish Secrets"));
        postLogin(password);
    });
    connect(m_credentials, &ChatCredentials::loadFailed, this, [this](bool retryable) {
        if (!m_sessionActive)
            setBusy(false);
        else if (retryable)
            retryLater(tr("Waiting for Sailfish Secrets"));
        else
            requireSignIn(tr("Cannot read saved sign-in. Sign in again."));
    });
    connect(m_credentials, &ChatCredentials::saved, this, [this](const QString &key) {
        if (!m_sessionActive) {
            m_credentials->remove(key);
            setBusy(false);
            return;
        }
        const QString previous = m_settings.value("secretId").toString();
        // Change the account, its cursor and its credential together, only
        // after successful authentication and encrypted storage verification.
        m_settings.setValue("baseUrl", m_baseUrl);
        m_settings.setValue("user", m_user);
        m_settings.setValue("lastSeenId", m_lastSeenId);
        m_settings.setValue("secretId", key);
        m_settings.setValue("autoLogin", true);
        m_settings.remove("password");
        m_settings.sync();
        if (m_settings.status() == QSettings::NoError) {
            m_credentials->remove(previous);
            setCredentialStatus(tr("Sign-in saved in Sailfish Secrets"));
        } else {
            setCredentialStatus(tr("Could not save sign-in settings"));
        }
        emit sessionChanged();
        finishLogin();
    });
    connect(m_credentials, &ChatCredentials::saveFailed, this, [this]() {
        if (!m_sessionActive) {
            setBusy(false);
            return;
        }
        setCredentialStatus(m_settings.contains("password")
                ? tr("Sailfish Secrets unavailable. Previous password setting retained.")
                : tr("Sign-in is for this session only. Sailfish Secrets unavailable."));
        finishLogin();
    });
    connect(m_credentials, &ChatCredentials::removeFailed, this, [this]() {
        setCredentialStatus(tr("Unable to remove a previous entry from Sailfish Secrets"));
    });
}

QString ChatChecker::lastCheckTime() const
{
    return activityTime(m_lastCheck);
}

QString ChatChecker::lastIncomingTime() const
{
    return activityTime(m_lastIncoming);
}

void ChatChecker::clearActivity()
{
    m_retrySeconds = 0;
    m_retryAtMs = 0;
    m_requestStartedMs = -1;
    m_refreshNetwork = false;
    m_lastFailure.clear();
    m_unreadChats = -1;
    m_lastCheck = QDateTime();
    m_lastIncoming = QDateTime();
    m_linkStatus.clear();
    emit activityChanged();
}

void ChatChecker::setStatus(const QString &value)
{
    if (m_status != value) {
        m_status = value;
        emit statusChanged();
    }
}

void ChatChecker::setCredentialStatus(const QString &value)
{
    if (m_credentialStatus != value) {
        m_credentialStatus = value;
        emit credentialStatusChanged();
    }
}

void ChatChecker::setLoggedIn(bool value)
{
    if (m_loggedIn != value) {
        m_loggedIn = value;
        emit loggedInChanged();
    }
}

void ChatChecker::setBusy(bool value)
{
    if (m_busy != value) {
        m_busy = value;
        emit busyChanged();
    }
}

bool ChatChecker::isChatUrl(const QUrl &url) const
{
    return !m_baseUrl.isEmpty() && serverOrigin(url) == m_baseUrl;
}

QString ChatChecker::viewerStartUrl() const
{
    if (!m_loggedIn)
        return QString();
    // The WebView owns its own cookies. After logout or an account change,
    // start at the login form even if the engine retained an older cookie.
    const bool resume = m_settings.value("viewerAccount").toString() == m_positionKey;
    return m_baseUrl + (resume ? "/" : "/login");
}

void ChatChecker::viewerOpened()
{
    if (m_loggedIn)
        m_settings.setValue("viewerAccount", m_positionKey);
}

void ChatChecker::viewerNeedsLogin()
{
    m_settings.remove("viewerAccount");
}

bool ChatChecker::matchesStoredAccount() const
{
    return !m_user.isEmpty() && !m_baseUrl.isEmpty()
            && m_settings.value("user").toString() == m_user
            && configuredServer(m_settings.value("baseUrl", defaultServer).toString()) == m_baseUrl;
}

bool ChatChecker::canForget() const
{
    return m_settings.contains("secretId") || m_settings.contains("password");
}

void ChatChecker::loadPosition(bool upgrade)
{
    m_positionKey = "positions/" + QString::fromLatin1(
            QUrl::toPercentEncoding(m_baseUrl + "/" + m_user));
    // Migrate only the account that owned the old single cursor.
    const int legacy = m_settings.value("lastSeenId", 0).toInt();
    if (upgrade && legacy > 0 && matchesStoredAccount() && !m_settings.contains(m_positionKey))
        m_settings.setValue(m_positionKey, legacy);

    m_hasPosition = m_settings.contains(m_positionKey);
    m_lastSeenId = m_settings.value(m_positionKey, 0).toInt();
    m_lastFailure = m_settings.value("lastFailure/" + m_positionKey).toString();
    emit lastSeenIdChanged();
    emit activityChanged();
}

void ChatChecker::setLastSeenId(int value)
{
    m_hasPosition = true;
    m_lastSeenId = value;
    m_settings.setValue(m_positionKey, value);
    if (matchesStoredAccount())
        m_settings.setValue("lastSeenId", value);
    emit lastSeenIdChanged();
}

void ChatChecker::startSession()
{
    if (!m_sessionActive || m_busy || m_loggedIn)
        return;
    beginLogin();
}

bool ChatChecker::signIn(const QString &server, const QString &user, const QString &password)
{
    if (m_busy || m_sessionActive)
        return false;
    const QString origin = configuredServer(server);
    if (origin.isEmpty()) {
        setStatus(tr("Use an HTTPS server address without a path"));
        return false;
    }
    if (user.trimmed().isEmpty() || password.isEmpty()) {
        setStatus(tr("Enter a username and password"));
        return false;
    }

    m_baseUrl = origin;
    m_user = user.trimmed();
    loadPosition();
    m_settings.setValue("autoLogin", false);
    viewerNeedsLogin();
    setCredentialStatus(QString());
    m_pendingPassword = password;
    m_retrySeconds = 0;
    m_renewing = false;
    m_sessionActive = true;
    emit accountChanged();
    emit sessionChanged();
    beginLogin();
    return true;
}

void ChatChecker::beginLogin()
{
    setBusy(true);
    setStatus(tr("Signing in…"));
    if (m_pendingPassword.isEmpty() && matchesStoredAccount()
            && m_settings.value("autoLogin", true).toBool()) {
        const QString key = m_settings.value("secretId").toString();
        if (!key.isEmpty()) {
            m_credentials->load(key);
            return;
        }
        if (m_baseUrl == defaultServer)
            m_pendingPassword = m_settings.value("password").toString();
    }
    if (!m_pendingPassword.isEmpty()) {
        postLogin(m_pendingPassword);
    } else {
        requireSignIn(tr("Sign in required"));
    }
}

void ChatChecker::prepareNetwork()
{
    if (!m_refreshNetwork)
        return;

    // Drop stale sockets and bearer state after a route change. Keep the
    // in-memory session cookies so a failed poll doesn't force another login.
    QNetworkAccessManager *old = m_network;
    m_network = new QNetworkAccessManager(this);
    if (m_loggedIn) {
        QNetworkCookieJar *cookies = old->cookieJar();
        cookies->setParent(m_network);
        m_network->setCookieJar(cookies);
    }
    old->deleteLater();
    m_refreshNetwork = false;
}

void ChatChecker::watchRequest(QNetworkReply *reply)
{
    m_request = reply;
    m_requestStartedMs = elapsedIncludingSleepMs();
    connect(reply, &QNetworkReply::finished, this, [this]() { m_request.clear(); });
    QTimer::singleShot(requestTimeoutMs, reply, &QNetworkReply::abort);
}

void ChatChecker::postLogin(const QString &password)
{
    prepareNetwork();
    m_network->setCookieJar(new QNetworkCookieJar(m_network));
    QNetworkRequest request = requestFor(QUrl(m_baseUrl + "/login"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    const QByteArray form = "user=" + QUrl::toPercentEncoding(m_user)
            + "&password=" + QUrl::toPercentEncoding(password);
    QNetworkReply *reply = m_network->post(request, form);
    watchRequest(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        handleLoginReply(reply);
    });
}

void ChatChecker::handleLoginReply(QNetworkReply *reply)
{
    if (!m_sessionActive) {
        setBusy(false);
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) {
        requireSignIn(tr("Sign-in rejected. Please check your credentials."));
        return;
    }
    if (temporaryFailure(status, reply)) {
        retryRequest(reply, status);
        return;
    }
    const QUrl location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    if (status != 303 || reply->error() != QNetworkReply::NoError
            || location.isEmpty() || !isChatUrl(reply->url().resolved(location))) {
        requireSignIn(tr("Unexpected sign-in response (%1)").arg(status));
        return;
    }

    bool authenticated = false;
    bool sameUser = false;
    const auto cookies = m_network->cookieJar()->cookiesForUrl(QUrl(m_baseUrl + "/poll"));
    for (const QNetworkCookie &cookie : cookies) {
        if (cookie.name() == "dotdot_auth")
            authenticated = !cookie.value().isEmpty();
        if (cookie.name() == "dotdot_user")
            sameUser = cookie.value() == m_user.toUtf8();
    }
    if (!authenticated || !sameUser) {
        requireSignIn(tr("Could not confirm the signed-in account"));
        return;
    }

    if (m_pendingPassword.isEmpty()) {
        finishLogin();
        return;
    }

    m_credentials->save(m_baseUrl, m_user, m_pendingPassword);
}

void ChatChecker::finishLogin()
{
    m_pendingPassword.clear();
    m_retrySeconds = 0;
    emit activityChanged();
    setLoggedIn(true);
    poll();
}

void ChatChecker::requireSignIn(const QString &message)
{
    m_pendingPassword.clear();
    m_sessionActive = false;
    m_renewing = false;
    clearActivity();
    m_network->setCookieJar(new QNetworkCookieJar(m_network));
    viewerNeedsLogin();
    m_settings.setValue("autoLogin", false);
    m_settings.sync();
    setLoggedIn(false);
    setCredentialStatus(QString());
    setStatus(message);
    setBusy(false);
    emit sessionChanged();
    emit sessionEnded();
}

void ChatChecker::retryRequest(QNetworkReply *reply, int status)
{
    if (status >= 400 || (status && reply->error() == QNetworkReply::NoError)) {
        retryLater(tr("Chat server returned HTTP %1").arg(status));
        return;
    }

    // Never persist a URL, response body or raw network error string.
    QString reason;
    switch (reply->error()) {
    case QNetworkReply::OperationCanceledError: // Our request deadline calls abort().
    case QNetworkReply::TimeoutError:
        reason = tr("Chat request timed out");
        break;
    case QNetworkReply::HostNotFoundError:
        reason = tr("Chat server name lookup failed");
        break;
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
        reason = tr("Network connection interrupted");
        break;
    case QNetworkReply::SslHandshakeFailedError:
        retryLater(tr("Secure connection failed"));
        return;
    default:
        reason = tr("Chat network error %1").arg(int(reply->error()));
    }
    retryLater(reason, true);
}

void ChatChecker::retryLater(const QString &message, bool networkFailure)
{
    m_refreshNetwork = networkFailure;
    const int limit = networkFailure ? 60 : 300;
    m_retrySeconds = m_retrySeconds == 0 ? 10 : qMin(limit, m_retrySeconds * 2);
    m_retryAtMs = elapsedIncludingSleepMs() + m_retrySeconds * 1000;
    m_lastFailure = QDateTime::currentDateTime().toString("dd MMM HH:mm:ss") + " · " + message;
    m_settings.setValue("lastFailure/" + m_positionKey, m_lastFailure);
    emit activityChanged();
    setStatus(tr("%1. Retry after %2 seconds.").arg(message).arg(m_retrySeconds));
    setBusy(false);
}

void ChatChecker::resetSession()
{
    // A reply already in flight must not sign us back in or publish an alert.
    // Keep busy until it finishes so it cannot be confused with a new login.
    m_sessionActive = false;
    m_pendingPassword.clear();
    m_network->setCookieJar(new QNetworkCookieJar(m_network));
    const QString key = m_settings.value("secretId").toString();
    viewerNeedsLogin();
    m_settings.setValue("autoLogin", false);
    m_settings.remove("secretId");
    m_settings.remove("lastFailure/" + m_positionKey);
    m_settings.remove("password");
    m_settings.sync();
    clearActivity();
    m_renewing = false;
    setLoggedIn(false);
    setCredentialStatus(m_settings.status() == QSettings::NoError
            ? QString() : tr("Could not clear sign-in settings"));
    setStatus(tr("Signed out"));
    emit sessionChanged();
    emit sessionEnded();
    m_credentials->remove(key);
}

void ChatChecker::checkWhenDue(bool recoveryHint)
{
    if (!m_sessionActive)
        return;
    const qint64 now = elapsedIncludingSleepMs();
    if (m_busy) {
        // The ordinary request timer can still have time left after suspend.
        if (m_request && !m_request->isFinished() && now - m_requestStartedMs >= requestTimeoutMs)
            m_request->abort();
        return;
    }
    // Coalesce a reconnect, foreground event and the normal ten-second tick.
    // Only transport errors can have their backoff shortened by a recovery hint.
    if (recoveryHint && m_refreshNetwork)
        m_retryAtMs = now;
    if ((m_requestStartedMs >= 0 && now - m_requestStartedMs < 9000)
            || (retrying() && now < m_retryAtMs))
        return;
    checkNow();
}

void ChatChecker::checkNow()
{
    if (m_busy || !m_sessionActive)
        return;
    if (!m_loggedIn) {
        beginLogin();
        return;
    }
    setBusy(true);
    poll();
}

void ChatChecker::poll()
{
    setStatus(tr("Checking…"));
    QUrl url(m_baseUrl + "/poll");
    QUrlQuery query;
    query.addQueryItem("after_id", QString::number(m_lastSeenId));
    query.addQueryItem("pling", "1");
    const int through = m_settings.value("through/" + m_positionKey).toInt();
    if (through > m_lastSeenId)
        query.addQueryItem("through_id", QString::number(through));
    url.setQuery(query);
    prepareNetwork();
    QNetworkReply *reply = m_network->get(requestFor(url));
    watchRequest(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        handlePollReply(reply);
    });
}

void ChatChecker::handlePollReply(QNetworkReply *reply)
{
    if (!m_sessionActive) {
        setBusy(false);
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) {
        setLoggedIn(false);
        if (!m_renewing && matchesStoredAccount() && canForget()
                && m_settings.value("autoLogin", true).toBool()) {
            m_renewing = true;
            beginLogin();
        } else {
            requireSignIn(tr("Session expired. Please sign in again."));
        }
        return;
    }

    if (reply->error() != QNetworkReply::NoError || status != 200) {
        retryRequest(reply, status);
        return;
    }

    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &error);
    const QJsonObject obj = doc.object();
    const int latest = obj.value("latest_message_id").toInt(-1);
    if (error.error != QJsonParseError::NoError || !doc.isObject() || latest < 0
            || !obj.value("has_unseen_from_others").isBool()) {
        retryLater(tr("Invalid chat response"));
        return;
    }

    const bool incoming = obj.value("has_unseen_from_others").toBool();
    const QJsonObject pling = obj.value("pling").toObject();
    QJsonArray alerts;
    if (obj.contains("pling")) {
        alerts = pling.value("alerts").toArray();
        if (pling.value("version").toInt() != 1 || !pling.value("alerts").isArray()
                || incoming != !alerts.isEmpty() || !validAlerts(alerts, m_lastSeenId, latest)) {
            retryLater(tr("Invalid notification targets"));
            return;
        }
        if (pling.value("account").toString() != m_user) {
            requireSignIn(tr("Chat account changed. Please sign in again."));
            return;
        }
        m_linkStatus = tr("Message links supported");
    } else {
        // The old response has no message address. The cursor might be our own post.
        m_linkStatus = tr("Message links need a newer chat server");
        if (incoming) {
            QJsonObject legacy;
            legacy.insert("title", QStringLiteral("Pling"));
            legacy.insert("sender", obj.value("latest_other_sender"));
            legacy.insert("preview", obj.value("latest_other_preview"));
            alerts.append(legacy);
        }
    }

    m_renewing = false;
    m_lastCheck = QDateTime::currentDateTime();
    m_unreadChats = countUnreadChats(obj.value("chats").toArray());
    if (!m_hasPosition) {
        setLastSeenId(latest);
        setStatus(tr("Baseline set to %1").arg(latest));
    } else if (latest > m_lastSeenId) {
        if (incoming) {
            if (!publishAlerts(alerts, latest)) {
                retryLater(tr("Could not publish all chat notifications"));
                return;
            }
            m_lastIncoming = m_lastCheck;
            setStatus(tr("New message received"));
        } else {
            setStatus(tr("No new messages from others"));
        }
        setLastSeenId(latest);
    } else {
        setStatus(tr("No new messages"));
    }
    if (m_settings.contains("through/" + m_positionKey)) {
        m_settings.remove("through/" + m_positionKey);
        m_settings.remove("confirmed/" + m_positionKey);
        m_settings.sync();
    }
    m_retrySeconds = 0;
    emit activityChanged();
    setBusy(false);
}

void ChatChecker::notificationPresented(const QString &eventId)
{
    if (eventId == m_waitingForPublication)
        m_waitingForPublication.clear();
}

bool ChatChecker::publishAlerts(const QJsonArray &alerts, int throughId)
{
    const QString receiptKey = "confirmed/" + m_positionKey;
    QStringList confirmed = m_settings.value(receiptKey).toStringList();
    // Keep retries within this batch even when more messages arrive meanwhile.
    m_settings.setValue("through/" + m_positionKey, throughId);
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError)
        return false;
    for (const QJsonValue &value : alerts) {
        const QJsonObject alert = value.toObject();
        const QString recipient = alert.value("recipient").toString();
        const QString id = recipient.isEmpty() ? "legacy-" + QString::number(throughId)
                                               : QString::number(alert.value("message_id").toInt());
        if (confirmed.contains(id))
            continue;
        const int count = alert.value("count").toInt(1);
        QString title = alert.value("title").toString().simplified();
        const QString sender = alert.value("sender").toString().simplified();
        QString body = alert.value("preview").toString().simplified();
        if (!sender.isEmpty() && title.compare(sender, Qt::CaseInsensitive) != 0)
            body = body.isEmpty() ? sender : sender + QStringLiteral(": ") + body;
        if (count > 1)
            title = tr("%1 (%2)").arg(title).arg(count);

        // QML publishes synchronously and confirms a positive Nemo ID before returning.
        m_waitingForPublication = id;
        emit notifyRequested(id, title, body.isEmpty() ? tr("New message") : body,
                             recipient, confirmed.isEmpty());
        if (!m_waitingForPublication.isEmpty()) {
            m_waitingForPublication.clear();
            return false;
        }
        confirmed.append(id);
        m_settings.setValue(receiptKey, confirmed);
        m_settings.sync();
        if (m_settings.status() != QSettings::NoError)
            return false;
    }
    return true;
}
