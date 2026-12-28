#include "pollingcoordinator.h"

#include "chatchecker.h"
#include "d2dsource.h"

#include <QGuiApplication>
#include <QNetworkConfigurationManager>
#include <QTimer>
#include <keepalive/backgroundactivity.h>

PollingCoordinator::PollingCoordinator(ChatChecker *chatSource,
                                       D2DSource *d2dSource,
                                       QObject *parent)
    : QObject(parent)
    , m_chatSource(chatSource)
    , m_d2dSource(d2dSource)
    , m_pollTimer(new QTimer(this))
    , m_retryWake(new BackgroundActivity(this))
    , m_wakeBudget(new QTimer(this))
{
    m_pollTimer->setInterval(10000);

    connect(m_pollTimer, &QTimer::timeout,
            this, &PollingCoordinator::checkTimedSources);
    connect(m_chatSource, &ChatChecker::busyChanged,
            this, &PollingCoordinator::busyChanged);
    connect(m_d2dSource, &D2DSource::busyChanged,
            this, &PollingCoordinator::busyChanged);

    // A route may change while another interface keeps the phone online.
    auto *networks = new QNetworkConfigurationManager(this);
    const auto recoverChat = [this]() {
        if (pollingActive())
            m_chatSource->checkWhenDue(true);
    };
    connect(networks, &QNetworkConfigurationManager::onlineStateChanged, this,
            [recoverChat](bool online) {
        if (online)
            recoverChat();
    });
    connect(networks, &QNetworkConfigurationManager::configurationChanged, this,
            [this, networks, recoverChat]() {
        if (m_chatSource->retrying() && networks->isOnline())
            recoverChat();
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [recoverChat](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            recoverChat();
    });

    // Only a failed check needs a Sailfish wake. A successful retry or pause
    // cancels it. Never hold the CPU awake indefinitely for a hanging request.
    m_wakeBudget->setSingleShot(true);
    connect(m_wakeBudget, &QTimer::timeout, this, &PollingCoordinator::updateRetryWake);
    connect(m_retryWake, &BackgroundActivity::running, this, [this]() {
        if (!m_retryWake->isRunning())
            return;
        if (!pollingActive() || !m_chatSource->retrying()) {
            updateRetryWake();
            return;
        }
        m_wakeBudget->start(12000);
        m_chatSource->checkWhenDue();
        if (!m_chatSource->busy() && m_wakeBudget->isActive())
            updateRetryWake();
    });
    connect(m_chatSource, &ChatChecker::busyChanged, this, [this]() {
        if (!m_chatSource->busy())
            updateRetryWake();
    });
    connect(this, &PollingCoordinator::pollingActiveChanged,
            this, &PollingCoordinator::updateRetryWake);
    connect(m_chatSource, &ChatChecker::sessionEnded, this, [this]() {
        updateRetryWake();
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

void PollingCoordinator::updateRetryWake()
{
    m_wakeBudget->stop();
    if (!pollingActive() || !m_chatSource->sessionActive() || !m_chatSource->retrying()) {
        if (!m_retryWake->isStopped())
            m_retryWake->stop();
    } else if (!m_retryWake->isWaiting()) {
        const int delay = qMax(60, m_chatSource->retryDelaySeconds());
        m_retryWake->wait(delay, delay + 30);
    }
}
