// SPDX-License-Identifier: MIT
#include "nmconnections.h"

#include <NetworkManagerQt/ActiveConnection>
#include <NetworkManagerQt/Connection>
#include <NetworkManagerQt/ConnectionSettings>
#include <NetworkManagerQt/Manager>
#include <NetworkManagerQt/Settings>
#include <NetworkManagerQt/VpnSetting>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <pwd.h>
#include <unistd.h>

// By NM itself, not NetworkManagerQt's list, which learns of a new connection only later, by a signal.
static NetworkManager::Connection::Ptr connection(const QString &uuid)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.NetworkManager"),
                                                    QStringLiteral("/org/freedesktop/NetworkManager/Settings"),
                                                    QStringLiteral("org.freedesktop.NetworkManager.Settings"),
                                                    QStringLiteral("GetConnectionByUuid"));
    m.setArguments({uuid});
    const QDBusReply<QDBusObjectPath> reply = QDBusConnection::systemBus().call(m, QDBus::Block, 10000);
    if (!reply.isValid())
        return {};
    return NetworkManager::Connection::Ptr(new NetworkManager::Connection(reply.value().path()));
}

static QString user()
{
    const struct passwd *pw = getpwuid(getuid());
    return pw ? QString::fromLocal8Bit(pw->pw_name) : QString();
}

static NMVariantMapMap withSecrets(const NetworkManager::ConnectionSettings::Ptr &settings, const NMStringMap &secrets)
{
    NMVariantMapMap map = settings->toMap();
    QVariantMap vpn = map.value(QStringLiteral("vpn"));
    vpn.insert(QStringLiteral("secrets"), QVariant::fromValue(secrets));
    map.insert(QStringLiteral("vpn"), vpn);
    return map;
}

std::optional<PnvConnections::Connection> PnvNmConnections::find(const QString &uuid)
{
    const NetworkManager::Connection::Ptr c = connection(uuid);
    if (!c)
        return std::nullopt;
    Connection out;
    const auto settings = c->settings();
    const auto vpn = settings->setting(NetworkManager::Setting::Vpn).staticCast<NetworkManager::VpnSetting>();
    out.name = settings->id();
    out.data = vpn ? vpn->data() : NMStringMap();
    out.userName = vpn ? vpn->username() : QString();
    QDBusPendingReply<NMVariantMapMap> secrets = c->secrets(QStringLiteral("vpn"));
    secrets.waitForFinished();
    if (secrets.isValid())
        out.secrets = qdbus_cast<NMStringMap>(secrets.value().value(QStringLiteral("vpn")).value(QStringLiteral("secrets")));
    for (const auto &ac : NetworkManager::activeConnections())
        out.active = out.active || ac->uuid() == uuid;
    return out;
}

QString PnvNmConnections::create(const QString &service, const QString &name, const NMStringMap &data,
                                 const NMStringMap &secrets, QString *error, const QString &userName)
{
    NetworkManager::ConnectionSettings::Ptr settings(new NetworkManager::ConnectionSettings(NetworkManager::ConnectionSettings::Vpn));
    const QString uuid = NetworkManager::ConnectionSettings::createNewUuid(), owner = user();
    settings->setId(name);
    settings->setUuid(uuid);
    settings->setAutoconnect(false);
    settings->addToPermissions(owner, QString());
    auto vpn = settings->setting(NetworkManager::Setting::Vpn).staticCast<NetworkManager::VpnSetting>();
    vpn->setServiceType(service);
    vpn->setData(data);
    if (!userName.isEmpty())
        vpn->setUsername(userName);
    vpn->setInitialized(true);
    QDBusPendingReply<QDBusObjectPath> reply = NetworkManager::addConnection(withSecrets(settings, secrets));
    reply.waitForFinished();
    if (reply.isError()) {
        if (error)
            *error = reply.error().message();
        return {};
    }
    // The profile is the user's alone: checked as NM stored it (9.19).
    const NetworkManager::Connection::Ptr c = connection(uuid);
    if (!c || !c->settings()->permissions().contains(owner)) {
        if (c)
            c->remove();
        if (error)
            *error = QStringLiteral("the new connection is not the user's own");
        return {};
    }
    return uuid;
}

bool PnvNmConnections::update(const QString &uuid, const QString &name, const NMStringMap &data,
                              const NMStringMap &secrets, QString *error, const QString &userName)
{
    const NetworkManager::Connection::Ptr c = connection(uuid);
    if (!c)
        return false;
    auto settings = c->settings();
    settings->setId(name);
    const auto vpn = settings->setting(NetworkManager::Setting::Vpn).staticCast<NetworkManager::VpnSetting>();
    vpn->setData(data);
    if (!userName.isEmpty())
        vpn->setUsername(userName);
    QDBusPendingReply<> reply = c->update(withSecrets(settings, secrets));
    reply.waitForFinished();
    if (reply.isError() && error)
        *error = reply.error().message();
    return !reply.isError();
}

void PnvNmConnections::remove(const QString &uuid)
{
    if (const NetworkManager::Connection::Ptr c = connection(uuid))
        c->remove().waitForFinished();
}

std::optional<bool> PnvNmConnections::exists(const QString &uuid)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.NetworkManager"),
                                                    QStringLiteral("/org/freedesktop/NetworkManager/Settings"),
                                                    QStringLiteral("org.freedesktop.NetworkManager.Settings"),
                                                    QStringLiteral("GetConnectionByUuid"));
    m.setArguments({uuid});
    const QDBusMessage reply = QDBusConnection::systemBus().call(m, QDBus::Block, 10000);
    if (reply.type() != QDBusMessage::ErrorMessage)
        return true;
    if (reply.errorName() == QLatin1String("org.freedesktop.NetworkManager.Settings.InvalidConnection"))
        return false;
    return std::nullopt;
}

