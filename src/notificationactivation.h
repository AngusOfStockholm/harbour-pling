#ifndef NOTIFICATIONACTIVATION_H
#define NOTIFICATIONACTIVATION_H

#include <QObject>
#include <QSettings>
#include <QVariant>

class NotificationActivation : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.myorg.pling")

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString testLabel READ testLabel NOTIFY testChanged)
    Q_PROPERTY(QString testCode READ testCode NOTIFY testChanged)
    Q_PROPERTY(int testCount READ testCount NOTIFY testChanged)
    Q_PROPERTY(QString messageKey READ messageKey NOTIFY messageChanged)

public:
    explicit NotificationActivation(QObject *parent = nullptr);

    enum Startup { Primary, Forwarded, Unavailable };
    Startup registerReceiver();
    bool available() const { return m_available; }
    bool activationRequested() const { return m_activationRequested; }
    QString testLabel() const { return m_testLabel; }
    QString testCode() const { return m_testCode; }
    int testCount() const { return m_testCount; }
    QString messageKey() const { return m_messageKey; }

    Q_INVOKABLE QString prepareMessage(const QString &server, const QString &account,
                                       const QString &eventId, const QString &recipient);
    Q_INVOKABLE QString messageUrl(const QString &server, const QString &account,
                                   bool needsLogin) const;
    Q_INVOKABLE void finishMessage(const QString &key);
    Q_INVOKABLE QString prepareTest(const QString &label);
    Q_INVOKABLE QString codeFor(const QString &key) const;
    Q_INVOKABLE QVariantList actionsFor(const QString &key) const;
    Q_INVOKABLE void cancelTest(const QString &key);
    Q_INVOKABLE void dismissTest();

public slots:
    // Only these two slots are exported on the session bus.
    Q_SCRIPTABLE void Activate();
    Q_SCRIPTABLE void OpenNotification(const QString &key);

signals:
    void foregroundRequested();
    void testChanged();
    void messageChanged();

private:
    QString takeTest(const QString &key);

    QSettings m_settings;
    QSettings m_targets;
    QString m_messageKey;
    bool m_available = false;
    bool m_activationRequested = false;
    QString m_testLabel;
    QString m_testCode;
    int m_testCount = 0;
};

#endif // NOTIFICATIONACTIVATION_H
