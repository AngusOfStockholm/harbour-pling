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

    connect(m_chatSource, &ChatChecker::sessionEnded, this, [this]() {
        if (!m_d2dSource->canPoll())
            stopPolling();
    });
    const auto updateD2DPolling = [this]() {
        if (m_d2dSource->canPoll())
            startPolling();
        else if (!m_chatSource->sessionActive())
            stopPolling();
    };
    connect(m_d2dSource, &D2DSource::tokenChanged, this, updateD2DPolling);
    connect(m_d2dSource, &D2DSource::enabledChanged, this, updateD2DPolling);
    connect(m_d2dSource, &D2DSource::baseUrlChanged, this, updateD2DPolling);

    connect(m_chatSource, &ChatChecker::notifyRequested, this,
            [this](const QString &eventId, const QString &summary, const QString &body,
                   const QString &recipient, bool playSound) {
        emit notifyRequested("chat", eventId, summary, body, QString(), recipient, playSound);
    });

    connect(m_d2dSource, &D2DSource::notifyRequested, this,
            [this](const QString &eventId, const QString &summary,
                   const QString &body, const QString &targetUrl) {
        emit notifyRequested("d2d", eventId, summary, body, targetUrl, QString(), true);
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

void PollingCoordinator::startSession()
{
    if (m_chatSource->sessionActive()) {
        startPolling();
        m_chatSource->startSession();
    }
}

bool PollingCoordinator::signIn(const QString &server, const QString &user,
                                const QString &password)
{
    if (!m_chatSource->signIn(server, user, password))
        return false;
    startPolling();
    if (m_d2dSource->canPoll() && !m_d2dSource->busy())
        m_d2dSource->checkNow();
    return true;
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
    if (m_pollTimer->isActive() || (!m_chatSource->sessionActive() && !m_d2dSource->canPoll()))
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
    if (source == "chat")
        m_chatSource->notificationPresented(eventId);
    else if (source == "d2d")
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
    m_chatSource->checkWhenDue();

    if (m_d2dSource->canPoll() && !m_d2dSource->busy())
        m_d2dSource->checkNow();
}
