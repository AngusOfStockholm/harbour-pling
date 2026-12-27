#include "d2dsource.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

namespace {

static const char *SETTINGS_GROUP = "D2DSource";
static const char *KEY_BASE_URL = "baseUrl";
static const char *KEY_ENABLED = "enabled";
static const char *KEY_CURSOR = "cursor";

void saveSetting(const char *key, const QVariant &value)
{
    QSettings settings("harbour-pling", "harbour-pling");
    settings.beginGroup(SETTINGS_GROUP);
    settings.setValue(key, value);
    settings.endGroup();
}

QString validatedTargetUrl(const QString &value)
{
    QUrl url(value);

    if (!url.isValid() || url.scheme().toLower() != "https" || url.host().isEmpty())
        return QString();

    if (!url.userName().isEmpty() || !url.password().isEmpty())
        return QString();

    url.setScheme("https");
    return url.toString(QUrl::FullyEncoded);
}

}

D2DSource::D2DSource(QObject *parent)
    : QObject(parent)
    , m_baseUrl("https://chat.dotdot.se")
    , m_status("Ready")
    , m_enabled(false)
    , m_busy(false)
    , m_pageIndex(0)
    , m_pageHasMore(false)
{
    QSettings settings("harbour-pling", "harbour-pling");
    settings.beginGroup(SETTINGS_GROUP);
    m_baseUrl = settings.value(KEY_BASE_URL, m_baseUrl).toString();
    m_enabled = settings.value(KEY_ENABLED, m_enabled).toBool();
    m_cursor = settings.value(KEY_CURSOR, m_cursor).toString();
    settings.endGroup();

    if (m_enabled)
        m_status = "D2D token required";
}

QString D2DSource::baseUrl() const
{
    return m_baseUrl;
}

void D2DSource::setBaseUrl(const QString &value)
{
    const QString normalized = value.trimmed();

    if (m_baseUrl == normalized)
        return;

    m_baseUrl = normalized;
    saveSetting(KEY_BASE_URL, m_baseUrl);
    setCursor(QString());
    setStatus("D2D source changed; next check will establish a baseline");
    emit baseUrlChanged();
}

QString D2DSource::token() const
{
    return m_token;
}

void D2DSource::setToken(const QString &value)
{
    if (m_token == value)
        return;

    m_token = value;
    emit tokenChanged();

    if (m_enabled)
        setStatus(m_token.isEmpty() ? "D2D token required" : "Ready");
}

bool D2DSource::enabled() const
{
    return m_enabled;
}

void D2DSource::setEnabled(bool value)
{
    if (m_enabled == value)
        return;

    m_enabled = value;
    saveSetting(KEY_ENABLED, m_enabled);
    emit enabledChanged();

    if (!m_enabled)
        setStatus("D2D disabled");
    else if (m_token.isEmpty())
        setStatus("D2D token required");
    else
        setStatus("Ready");
}

QString D2DSource::cursor() const
{
    return m_cursor;
}

QString D2DSource::status() const
{
    return m_status;
}

bool D2DSource::busy() const
{
    return m_busy;
}

bool D2DSource::canPoll() const
{
    return m_enabled && !m_baseUrl.isEmpty() && !m_token.isEmpty();
}

void D2DSource::setCursor(const QString &value)
{
    if (m_cursor == value)
        return;

    m_cursor = value;
    saveSetting(KEY_CURSOR, m_cursor);
    emit cursorChanged();
}

void D2DSource::setStatus(const QString &value)
{
    if (m_status == value)
        return;

    m_status = value;
    emit statusChanged();
}

void D2DSource::setBusy(bool value)
{
    if (m_busy == value)
        return;

    m_busy = value;
    emit busyChanged();
}

void D2DSource::checkNow()
{
    if (m_busy) {
        setStatus("D2D check already active");
        return;
    }

    if (!m_enabled) {
        setStatus("D2D disabled");
        return;
    }

    if (m_token.isEmpty()) {
        setStatus("D2D token required");
        return;
    }

    QString endpoint = m_baseUrl.trimmed();
    while (endpoint.endsWith('/'))
        endpoint.chop(1);

    QUrl url(endpoint + "/api/v1/d2d/notification-events");
    if (!url.isValid() || url.scheme().toLower() != "https" || url.host().isEmpty()) {
        setStatus("D2D base URL must be valid HTTPS");
        return;
    }

    const bool establishingBaseline = m_cursor.isEmpty();
    QUrlQuery query;
    if (!establishingBaseline)
        query.addQueryItem("after", m_cursor);
    query.addQueryItem("limit", "50");
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    setBusy(true);
    setStatus(establishingBaseline ? "Establishing D2D baseline..."
                                   : "Checking D2D...");

    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, establishingBaseline]() {
        handleReply(reply, establishingBaseline);
    });
}

void D2DSource::resetCursor()
{
    if (m_busy) {
        setStatus("Cannot reset D2D cursor while checking");
        return;
    }

    setCursor(QString());
    setStatus("D2D cursor reset; next check will establish a baseline");
}

void D2DSource::handleReply(QNetworkReply *reply, bool establishingBaseline)
{
    const int statusCode =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();

    if (statusCode == 401 || statusCode == 403) {
        setBusy(false);
        setStatus(QString("D2D authentication failed (%1)").arg(statusCode));
        reply->deleteLater();
        return;
    }

    if (statusCode == 410) {
        setBusy(false);
        setStatus("D2D cursor expired; reset required");
        reply->deleteLater();
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        setBusy(false);
        setStatus(QString("D2D network error: %1").arg(reply->errorString()));
        reply->deleteLater();
        return;
    }

    if (statusCode < 200 || statusCode >= 300) {
        setBusy(false);
        setStatus(QString("Unexpected D2D response: %1").arg(statusCode));
        reply->deleteLater();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    reply->deleteLater();

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setBusy(false);
        setStatus(QString("Invalid D2D JSON: %1").arg(parseError.errorString()));
        return;
    }

    QList<Event> events;
    QString nextCursor;
    bool hasMore = false;
    QString errorMessage;
    if (!parseEvents(document.object(), &events, &nextCursor, &hasMore,
                     &errorMessage)) {
        setBusy(false);
        setStatus(errorMessage);
        return;
    }

    if (establishingBaseline) {
        setCursor(nextCursor);
        setBusy(false);
        setStatus("D2D baseline established");
        return;
    }

    m_pageEvents = events;
    m_pageIndex = 0;
    m_pageNextCursor = nextCursor;
    m_pageHasMore = hasMore;
    m_pendingEventId.clear();
    m_pendingEventCursor.clear();
    processNextEvent();
}

bool D2DSource::parseEvents(const QJsonObject &root, QList<Event> *events,
                            QString *nextCursor, bool *hasMore,
                            QString *errorMessage) const
{
    if (root.value("version").toInt(-1) != 1) {
        *errorMessage = "Unsupported or missing D2D response version";
        return false;
    }

    const QJsonValue eventsValue = root.value("events");
    const QJsonValue nextCursorValue = root.value("next_cursor");
    const QJsonValue hasMoreValue = root.value("has_more");

    if (!eventsValue.isArray() || !nextCursorValue.isString()
            || nextCursorValue.toString().isEmpty() || !hasMoreValue.isBool()) {
        *errorMessage = "Malformed D2D response envelope";
        return false;
    }

    QSet<QString> eventIds;
    const QJsonArray array = eventsValue.toArray();
    for (const QJsonValue &value : array) {
        if (!value.isObject()) {
            *errorMessage = "Malformed D2D event";
            return false;
        }

        const QJsonObject object = value.toObject();
        Event event;
        event.id = object.value("id").toString();
        event.cursor = object.value("cursor").toString();
        event.type = object.value("type").toString();

        if (event.id.isEmpty() || event.cursor.isEmpty() || event.type.isEmpty()
                || eventIds.contains(event.id)) {
            *errorMessage = "Malformed or duplicate D2D event identity";
            return false;
        }
        eventIds.insert(event.id);

        if (event.type == "impression.created") {
            event.releaseTitle = object.value("release").toObject()
                    .value("title").toString().simplified();
            event.preview = object.value("message").toObject()
                    .value("preview").toString().simplified().left(160);
            event.targetUrl = validatedTargetUrl(object.value("target").toObject()
                                                 .value("url").toString());
        }

        events->append(event);
    }

    *nextCursor = nextCursorValue.toString();
    *hasMore = hasMoreValue.toBool();
    return true;
}

void D2DSource::processNextEvent()
{
    while (m_pageIndex < m_pageEvents.size()) {
        const Event event = m_pageEvents.at(m_pageIndex++);

        if (event.type != "impression.created") {
            setCursor(event.cursor);
            continue;
        }

        QString body = event.releaseTitle.isEmpty()
                ? QString("New impression")
                : QString("%1 — New impression").arg(event.releaseTitle);
        if (!event.preview.isEmpty())
            body += QString("\n%1").arg(event.preview);

        m_pendingEventId = event.id;
        m_pendingEventCursor = event.cursor;
        emit notifyRequested(event.id, "D2D", body, event.targetUrl);
        return;
    }

    setCursor(m_pageNextCursor);
    finishPage("D2D caught up");
}

void D2DSource::notificationPresented(const QString &eventId)
{
    if (m_pendingEventId.isEmpty() || eventId != m_pendingEventId)
        return;

    setCursor(m_pendingEventCursor);
    m_pendingEventId.clear();
    m_pendingEventCursor.clear();
    processNextEvent();
}

void D2DSource::notificationPresentationFailed(const QString &eventId)
{
    if (m_pendingEventId.isEmpty() || eventId != m_pendingEventId)
        return;

    m_pageEvents.clear();
    m_pageIndex = 0;
    m_pageNextCursor.clear();
    m_pageHasMore = false;
    m_pendingEventId.clear();
    m_pendingEventCursor.clear();
    setBusy(false);
    setStatus("D2D notification presentation failed; event will be retried");
}

void D2DSource::finishPage(const QString &statusText)
{
    const bool fetchNextPage = m_pageHasMore;
    m_pageEvents.clear();
    m_pageIndex = 0;
    m_pageNextCursor.clear();
    m_pageHasMore = false;
    setBusy(false);
    setStatus(fetchNextPage ? "D2D page handled; fetching more..." : statusText);

    if (fetchNextPage)
        QTimer::singleShot(0, this, SLOT(checkNow()));
}
