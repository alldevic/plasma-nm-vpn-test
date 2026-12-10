// SPDX-License-Identifier: MIT
#include "managedbanner.h"

#include <KLocalizedString>
#include <QAction>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include "pnv-profile.h"

static QDBusMessage call(const QString &method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("io.github.alldevic.PlasmaNmVpn"), QStringLiteral("/Subscriptions"),
                                                    QStringLiteral("io.github.alldevic.PlasmaNmVpn.Subscriptions"), method);
    m.setArguments(args);
    return m;
}

PnvManagedBanner::PnvManagedBanner(QWidget *parent)
    : KMessageWidget(parent)
{
    setObjectName(QStringLiteral("managedBy"));
    setMessageType(KMessageWidget::Information);
    setWordWrap(true);
    setCloseButtonVisible(false);
    hide();
    m_detach = new QAction(i18nc("@action:button", "Detach"), this);
    m_detach->setObjectName(QStringLiteral("detach"));
    connect(m_detach, &QAction::triggered, this, [this] {
        QDBusConnection::sessionBus().call(call(QStringLiteral("Detach"), {m_service, m_server, m_port}), QDBus::Block, 5000);
        animatedHide();
    });
    addAction(m_detach);
}

void PnvManagedBanner::check(const QString &service, const NMStringMap &data, const QString &userName)
{
    m_service = service;
    m_server = data.value(QStringLiteral("server"));
    m_port = data.value(QStringLiteral("port"), data.value(QStringLiteral("ports")));
    if (m_server.isEmpty())
        return;
    const QString id = userName.startsWith(QLatin1String(PNV_AUTO_MARKER)) ? userName.mid(QLatin1String(PNV_AUTO_MARKER).size())
                                                                             : QString();
    if (id.size() != 36 || QUuid::fromString(id).isNull()) {
        managed();
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call(QStringLiteral("List"), {}), 3000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> reply = *w;
        const QJsonArray all = reply.isValid() ? QJsonDocument::fromJson(reply.value().toUtf8()).array() : QJsonArray();
        for (const QJsonValue &v : all) {
            const QJsonObject s = v.toObject();
            if (s.value(QStringLiteral("id")).toString() != id)
                continue;
            const QString title = s.value(QStringLiteral("title")).toString();
            removeAction(m_detach);
            setText(i18nc("@info", "The automatic choice of the subscription “%1”: it moves this connection to the "
                                   "subscription's best server, rewriting its address, port, credentials and TLS settings. "
                                   "To keep one server, turn the automatic choice off in System Settings. Your name, "
                                   "mode, lists, protection and DNS stay as you set them.",
                          title.isEmpty() ? s.value(QStringLiteral("host")).toString() : title));
            animatedShow();
            return;
        }
        managed();
    });
}

void PnvManagedBanner::managed()
{
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(call(QStringLiteral("ManagedBy"), {m_service, m_server, m_port}), 3000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> reply = *w;
        const QJsonObject o = reply.isValid() ? QJsonDocument::fromJson(reply.value().toUtf8()).object() : QJsonObject();
        if (o.isEmpty())
            return;
        setText(i18nc("@info", "Managed by the subscription “%1”: its updates change the server's address, port, "
                               "credentials and TLS settings. Your name, mode, lists, protection and DNS stay as you set them.",
                      o.value(QStringLiteral("title")).toString()));
        animatedShow();
    });
}
