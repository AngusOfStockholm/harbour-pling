#ifndef CHATCREDENTIALS_H
#define CHATCREDENTIALS_H

#include <QByteArray>
#include <QObject>
#include <QString>

namespace Sailfish { namespace Secrets { class SecretManager; } }

// This object is private to ChatChecker. Never expose the saved password to QML.
class ChatCredentials : public QObject
{
    Q_OBJECT

public:
    explicit ChatCredentials(QObject *parent = nullptr);
    void load(const QString &key);
    void save(const QString &server, const QString &user, const QString &password);
    void remove(const QString &key);

signals:
    void loaded(const QString &server, const QString &user, const QString &password);
    void loadFailed(bool retryable);
    void saved(const QString &key);
    void saveFailed();
    void removeFailed();

private:
    void read(const QString &key, const QByteArray &verify);
    Sailfish::Secrets::SecretManager *m_manager;
};

#endif
