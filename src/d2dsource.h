#ifndef D2DSOURCE_H
#define D2DSOURCE_H

#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

class QNetworkReply;
class QJsonObject;

class D2DSource : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)
    Q_PROPERTY(QString token READ token WRITE setToken NOTIFY tokenChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString cursor READ cursor NOTIFY cursorChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit D2DSource(QObject *parent = nullptr);

    QString baseUrl() const;
    void setBaseUrl(const QString &value);

    QString token() const;
    void setToken(const QString &value);

    bool enabled() const;
    void setEnabled(bool value);

    QString cursor() const;
    QString status() const;
    bool busy() const;
    bool canPoll() const;

    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void resetCursor();
    Q_INVOKABLE void notificationPresented(const QString &eventId);
    Q_INVOKABLE void notificationPresentationFailed(const QString &eventId);

signals:
    void baseUrlChanged();
    void tokenChanged();
    void enabledChanged();
    void cursorChanged();
    void statusChanged();
    void busyChanged();

    void notifyRequested(const QString &eventId,
                         const QString &summaryText,
                         const QString &bodyText,
                         const QString &targetUrl);

private:
    struct Event {
        QString id;
        QString cursor;
        QString type;
        QString releaseTitle;
        QString preview;
        QString targetUrl;
    };

    void setCursor(const QString &value);
    void setStatus(const QString &value);
    void setBusy(bool value);
    void handleReply(QNetworkReply *reply, bool establishingBaseline);
    bool parseEvents(const QJsonObject &root, QList<Event> *events,
                     QString *nextCursor, bool *hasMore,
                     QString *errorMessage) const;
    void processNextEvent();
    void finishPage(const QString &statusText);

    QNetworkAccessManager m_network;
    QString m_baseUrl;
    QString m_token;
    QString m_cursor;
    QString m_status;
    bool m_enabled;
    bool m_busy;

    QList<Event> m_pageEvents;
    int m_pageIndex;
    QString m_pageNextCursor;
    bool m_pageHasMore;
    QString m_pendingEventId;
    QString m_pendingEventCursor;
};

#endif // D2DSOURCE_H
