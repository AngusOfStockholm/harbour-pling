#include "notificationactivation.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>
#include <QStringList>
#include <QUuid>

namespace {

// Keep the service in sync with the existing Sailjail identity in the desktop file.
const QString service = QStringLiteral("org.myorg.pling");
const QString objectPath = QStringLiteral("/org/myorg/pling");
const QStringList testLabels = { QStringLiteral("A"), QStringLiteral("B") };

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
{
    m_settings.beginGroup("NotificationTests");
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
    const QString label = takeTest(key);
    if (label.isEmpty())
        return;
    m_testLabel = label;
    m_testCode = codeFor(key);
    ++m_testCount;
    emit testChanged();
    Activate();
}
