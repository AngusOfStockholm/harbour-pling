#include "chatcredentials.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <Secrets/deletesecretrequest.h>
#include <Secrets/secretmanager.h>
#include <Secrets/storedsecretrequest.h>
#include <Secrets/storesecretrequest.h>

using namespace Sailfish::Secrets;

namespace {

Secret::Identifier identifier(const QString &key)
{
    // Standalone device-locked secrets are encrypted before storage.
    return Secret::Identifier(QStringLiteral("harbour-pling-chat-") + key,
                              QString(), SecretManager::DefaultStoragePluginName);
}

bool retryableError(Result::ErrorCode code)
{
    switch (code) {
    case Result::SecretManagerNotInitializedError:
    case Result::DaemonError:
    case Result::SecretsDaemonLockedError:
    case Result::SecretsPluginIsLockedError:
    case Result::OperationRequiresUserInteraction:
    case Result::OperationRequiresSystemUserInteraction:
        return true;
    default:
        return false;
    }
}

}

ChatCredentials::ChatCredentials(QObject *parent)
    : QObject(parent), m_manager(new SecretManager(this))
{
}

void ChatCredentials::load(const QString &key)
{
    read(key, QByteArray());
}

void ChatCredentials::save(const QString &server, const QString &user,
                           const QString &password)
{
    // Do not replace a working credential until the new one can be read back.
    const QString key = QUuid::createUuid().toString().mid(1, 36);
    QJsonObject fields;
    fields.insert("server", server);
    fields.insert("user", user);
    fields.insert("password", password);
    const QByteArray data = QJsonDocument(fields).toJson(QJsonDocument::Compact);
    Secret secret(identifier(key));
    secret.setType(Secret::TypeBlob);
    secret.setData(data);

    StoreSecretRequest *request = new StoreSecretRequest(this);
    request->setManager(m_manager);
    request->setSecretStorageType(StoreSecretRequest::StandaloneDeviceLockSecret);
    request->setDeviceLockUnlockSemantic(SecretManager::DeviceLockKeepUnlocked);
    request->setAccessControlMode(SecretManager::OwnerOnlyMode);
    request->setEncryptionPluginName(SecretManager::DefaultEncryptionPluginName);
    request->setUserInteractionMode(SecretManager::PreventInteraction);
    request->setSecret(secret);
    connect(request, &Request::statusChanged, this, [this, request, key, data]() {
        if (request->status() != Request::Finished)
            return;
        request->deleteLater();
        if (request->result().code() == Result::Succeeded)
            read(key, data);
        else
            emit saveFailed();
    });
    request->startRequest();
}

void ChatCredentials::read(const QString &key, const QByteArray &verify)
{
    StoredSecretRequest *request = new StoredSecretRequest(this);
    request->setManager(m_manager);
    request->setIdentifier(identifier(key));
    request->setUserInteractionMode(SecretManager::PreventInteraction);
    connect(request, &Request::statusChanged, this, [this, request, key, verify]() {
        if (request->status() != Request::Finished)
            return;
        request->deleteLater();
        const Result result = request->result();
        const QByteArray data = request->secret().data();
        if (!verify.isEmpty()) {
            if (result.code() == Result::Succeeded && data == verify) {
                emit saved(key);
            } else {
                remove(key);
                emit saveFailed();
            }
            return;
        }
        if (result.code() != Result::Succeeded) {
            emit loadFailed(retryableError(result.errorCode()));
            return;
        }
        const QJsonObject fields = QJsonDocument::fromJson(data).object();
        emit loaded(fields.value("server").toString(), fields.value("user").toString(),
                    fields.value("password").toString());
    });
    request->startRequest();
}

void ChatCredentials::remove(const QString &key)
{
    if (key.isEmpty())
        return;
    DeleteSecretRequest *request = new DeleteSecretRequest(this);
    request->setManager(m_manager);
    request->setIdentifier(identifier(key));
    request->setUserInteractionMode(SecretManager::PreventInteraction);
    connect(request, &Request::statusChanged, this, [this, request]() {
        if (request->status() != Request::Finished)
            return;
        request->deleteLater();
        if (request->result().code() != Result::Succeeded)
            emit removeFailed();
    });
    request->startRequest();
}
