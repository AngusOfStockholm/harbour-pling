#include "notificationactivation.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {

// Keep the service in sync with the existing Sailjail identity in the desktop file.
const QString service = QStringLiteral("org.myorg.pling");
const QString objectPath = QStringLiteral("/org/myorg/pling");
const QStringList testLabels = { QStringLiteral("A"), QStringLiteral("B") };

QByteArray accountScope(const QString &server, const QString &account)
{
    return QCryptographicHash::hash(server.toUtf8() + '\n' + account.toUtf8(),
                                    QCryptographicHash::Sha256);
}

QVariantMap action(const QString &name, const QString &method, const QVariantList &args)
{
    QVariantMap result;
    result.insert("name", name);
    result.insert("service", service);
    result.insert("path", objectPath);
    result.insert("iface", service);
    result.insert("method", method);
    result.insert("arguments", args);
    return result;
}

}

NotificationActivation::NotificationActivation(QObject *parent)
    : QObject(parent)
    , m_settings("harbour-pling", "harbour-pling")
    , m_targets("harbour-pling", "harbour-pling")
{
    m_settings.beginGroup("NotificationTests");
    m_targets.beginGroup("ChatNotifications");
    const QString pending = m_targets.value("open").toString();
    if (m_targets.value("keys").toStringList().contains(pending))
        m_messageKey = pending;
}

NotificationActivation::Startup NotificationActivation::registerReceiver()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // A cold-start call can be delivered as soon as the name has an owner.
    if (!bus.isConnected() || !bus.registerObject(objectPath, this,
                                                  QDBusConnection::ExportScriptableSlots)) {
        qWarning() << "Pling notification receiver unavailable";
        return Unavailable;
    }
    if (bus.registerService(service)) {
        m_available = true;
        return Primary;
    }

    bus.unregisterObject(objectPath);
    if (bus.interface() && bus.interface()->isServiceRegistered(service).value()) {
        // A second launcher request must not create another viewer or poller.
        QDBusMessage request = QDBusMessage::createMethodCall(service, objectPath,
                                                              service, "Activate");
        request.setAutoStartService(false);
        if (bus.call(request, QDBus::Block, 2000).type() == QDBusMessage::ErrorMessage)
            qWarning() << "Could not activate the existing Pling window";
        return Forwarded;
    }
    qWarning() << "Pling notification service unavailable";
    return Unavailable;
}

QString NotificationActivation::prepareMessage(const QString &server, const QString &account,
                                               const QString &eventId, const QString &recipient)
{
    if (!m_available || eventId.toInt() <= 0 || recipient.size() != 32 || account.isEmpty())
        return QString();
    // Neither the message nor an arbitrary URL needs to be stored on the device.
    const QString key = QUuid::createUuid().toString().mid(1, 36);
    QVariantMap destination;
    destination.insert("scope", accountScope(server, account));
    destination.insert("message", eventId.toInt());
    destination.insert("recipient", recipient);
    QStringList keys = m_targets.value("keys").toStringList();
    keys.prepend(key);
    // Dismissals while the app is closed have no callback. Bound stale records
    // without evicting an in-progress sign-in or retry.
    while (keys.size() > 1024) {
        const int oldest = keys.size() - 1;
        m_targets.remove(keys.takeAt(keys.last() == m_messageKey ? oldest - 1 : oldest));
    }
    m_targets.setValue(key, destination);
    m_targets.setValue("keys", keys);
    m_targets.sync();
    if (m_targets.status() != QSettings::NoError) {
        qWarning() << "Could not save chat notification destination";
        return QString();
    }
    return key;
}

QString NotificationActivation::messageUrl(const QString &server, const QString &account,
                                           bool needsLogin) const
{
    if (m_messageKey.isEmpty() || account.isEmpty())
        return QString();
    const QVariantMap target = m_targets.value(m_messageKey).toMap();
    if (target.value("scope").toByteArray() != accountScope(server, account))
        return QString();
    const int messageId = target.value("message").toInt();
    const QString recipient = target.value("recipient").toString();
    QUrl address(server, QUrl::StrictMode);
    if (messageId <= 0 || recipient.size() != 32 || !address.isValid()
            || address.scheme() != "https" || address.host().isEmpty() || !address.userInfo().isEmpty())
        return QString();
    QUrlQuery query;
    if (needsLogin) {
        address.setPath("/login");
        query.addQueryItem("message_id", QString::number(messageId));
    } else {
        address.setPath("/messages/" + QString::number(messageId));
    }
    query.addQueryItem("recipient", recipient);
    address.setQuery(query);
    return address.toString(QUrl::FullyEncoded);
}

void NotificationActivation::finishMessage(const QString &key)
{
    QStringList keys = m_targets.value("keys").toStringList();
    if (!keys.removeOne(key))
        return;
    m_targets.remove(key);
    m_targets.setValue("keys", keys);
    if (key == m_messageKey) {
        m_messageKey.clear();
        m_targets.remove("open");
        emit messageChanged();
    }
    m_targets.sync();
}

QString NotificationActivation::prepareTest(const QString &label)
{
    if (!m_available || !testLabels.contains(label))
        return QString();

    // Persist before publishing. A dismissed entry may never send us a callback.
    // Bound the trial history and never reuse a key for another destination.
    const QString key = QUuid::createUuid().toString().mid(1, 36);
    QStringList pending = m_settings.value(label).toStringList();
    pending.prepend(key);
    while (pending.size() > 16)
        pending.removeLast();
    m_settings.setValue(label, pending);
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError) {
        qWarning() << "Could not save a Pling test destination";
        return QString();
    }
    return key;
}

QString NotificationActivation::codeFor(const QString &key) const
{
    return key.left(4).toUpper();
}

QVariantList NotificationActivation::actionsFor(const QString &key) const
{
    QVariantList actions;
    actions << action("default", "OpenNotification", QVariantList() << key)
            << action("app", "Activate", QVariantList());
    return actions;
}

QString NotificationActivation::takeTest(const QString &key)
{
    // The caller supplies only an opaque value. It is never a settings path or URL.
    if (key.size() != 36)
        return QString();
    for (const QString &label : testLabels) {
        QStringList pending = m_settings.value(label).toStringList();
        if (!pending.removeOne(key))
            continue;
        m_settings.setValue(label, pending);
        m_settings.sync();
        if (m_settings.status() != QSettings::NoError) {
            qWarning() << "Could not clear a Pling test destination";
            return QString();
        }
        return label;
    }
    return QString();
}

void NotificationActivation::cancelTest(const QString &key)
{
    takeTest(key);
}

void NotificationActivation::dismissTest()
{
    m_testLabel.clear();
    m_testCode.clear();
    emit testChanged();
}

void NotificationActivation::Activate()
{
    m_activationRequested = true;
    emit foregroundRequested();
}

void NotificationActivation::OpenNotification(const QString &key)
{
    if (key.isEmpty())
        return;
    // A repeat may arrive while sign-in or a connection retry is in progress.
    // Raise that window without launching a second navigation.
    if (key == m_messageKey) {
        Activate();
        return;
    }
    if (m_targets.value("keys").toStringList().contains(key)) {
        const QString previous = m_messageKey;
        m_messageKey = key;
        m_targets.setValue("open", key);
        if (!previous.isEmpty())
            finishMessage(previous);
        m_targets.sync();
        if (!m_testLabel.isEmpty())
            dismissTest();
        emit messageChanged();
        Activate();
        return;
    }
    const QString label = takeTest(key);
    if (label.isEmpty())
        return;
    m_testLabel = label;
    m_testCode = codeFor(key);
    ++m_testCount;
    emit testChanged();
    if (!m_messageKey.isEmpty())
        finishMessage(m_messageKey);
    Activate();
}
