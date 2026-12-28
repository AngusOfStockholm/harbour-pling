#ifndef POLLINGCOORDINATOR_H
#define POLLINGCOORDINATOR_H

#include <QObject>

class BackgroundActivity;
class ChatChecker;
class D2DSource;
class QTimer;

class PollingCoordinator : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool pollingActive READ pollingActive NOTIFY pollingActiveChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit PollingCoordinator(ChatChecker *chatSource,
                                D2DSource *d2dSource,
                                QObject *parent = nullptr);

    bool pollingActive() const;
    bool busy() const;

    void startSession();
    Q_INVOKABLE bool signIn(const QString &server, const QString &user,
                            const QString &password);
    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void startPolling();
    Q_INVOKABLE void stopPolling();
    Q_INVOKABLE void notificationPresented(const QString &source,
                                            const QString &eventId);
    Q_INVOKABLE void notificationPresentationFailed(const QString &source,
                                                     const QString &eventId);

signals:
    void pollingActiveChanged();
    void busyChanged();
    void notifyRequested(const QString &source,
                         const QString &eventId,
                         const QString &summaryText,
                         const QString &bodyText,
                         const QString &targetUrl,
                         const QString &recipient,
                         bool playSound);

private:
    void checkTimedSources();
    void updateRetryWake();

    ChatChecker *m_chatSource;
    D2DSource *m_d2dSource;
    QTimer *m_pollTimer;
    BackgroundActivity *m_retryWake;
    QTimer *m_wakeBudget;
};

#endif // POLLINGCOORDINATOR_H
