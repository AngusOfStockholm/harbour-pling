#include "pollingcoordinator.h"

#include "chatchecker.h"
#include "d2dsource.h"

#include <QTimer>

PollingCoordinator::PollingCoordinator(ChatChecker *chatSource,
                                       D2DSource *d2dSource,
                                       QObject *parent)
    : QObject(parent)
    , m_chatSource(chatSource)
    , m_d2dSource(d2dSource)
    , m_pollTimer(new QTimer(this))
{
    m_pollTimer->setInterval(10000);

    connect(m_pollTimer, &QTimer::timeout,
            this, &PollingCoordinator::checkTimedSources);
    connect(m_chatSource, &ChatChecker::busyChanged,
            this, &PollingCoordinator::busyChanged);
    connect(m_d2dSource, &D2DSource::busyChanged,
            this, &PollingCoordinator::busyChanged);

    connect(m_chatSource, &ChatChecker::loginSucceeded, this, [this]() {
        startPolling();
    });
    connect(m_d2dSource, &D2DSource::tokenChanged, this, [this]() {
        if (m_d2dSource->canPoll())
            startPolling();
    });
    connect(m_d2dSource, &D2DSource::enabledChanged, this, [this]() {
        if (m_d2dSource->canPoll())
            startPolling();
    });

    connect(m_chatSource, &ChatChecker::notifyRequested, this,
            [this](const QString &summary, const QString &body) {
        emit notifyRequested("chat", QString(), summary, body, QString());
    });

    connect(m_d2dSource, &D2DSource::notifyRequested, this,
            [this](const QString &eventId, const QString &summary,
                   const QString &body, const QString &targetUrl) {
        emit notifyRequested("d2d", eventId, summary, body, targetUrl);
    });
}

bool PollingCoordinator::pollingActive() const
{
    return m_pollTimer->isActive();
}

bool PollingCoordinator::busy() const
{
    return m_chatSource->busy() || m_d2dSource->busy();
}

void PollingCoordinator::loginAndCheckNow()
{
    m_chatSource->loginAndCheckNow();

    if (m_d2dSource->canPoll() && !m_d2dSource->busy())
        m_d2dSource->checkNow();
}

void PollingCoordinator::checkNow()
{
    if (!m_chatSource->busy())
        m_chatSource->checkNow();

    if (m_d2dSource->canPoll() && !m_d2dSource->busy())
        m_d2dSource->checkNow();
}

void PollingCoordinator::startPolling()
{
    if (m_pollTimer->isActive())
        return;

    m_pollTimer->start();
    emit pollingActiveChanged();
}

void PollingCoordinator::stopPolling()
{
    if (!m_pollTimer->isActive())
        return;

    m_pollTimer->stop();
    emit pollingActiveChanged();
}

void PollingCoordinator::notificationPresented(const QString &source,
                                                const QString &eventId)
{
    if (source == "d2d")
        m_d2dSource->notificationPresented(eventId);
}

void PollingCoordinator::notificationPresentationFailed(const QString &source,
                                                         const QString &eventId)
{
    if (source == "d2d")
        m_d2dSource->notificationPresentationFailed(eventId);
}

void PollingCoordinator::checkTimedSources()
{
    if (m_chatSource->loggedIn() && !m_chatSource->busy()
            && !m_chatSource->chat().isEmpty()) {
        m_chatSource->checkNow();
    }

    if (m_d2dSource->canPoll() && !m_d2dSource->busy())
        m_d2dSource->checkNow();
}
