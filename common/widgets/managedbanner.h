// SPDX-License-Identifier: MIT
#pragma once

#include <KMessageWidget>
#include <NetworkManagerQt/GenericTypes>

#include "pnv_widgets_export.h"

// "Managed by <subscription>" (9.19): the editors see only the vpn setting, so the updater is asked by the service,
// server and port whether one of its subscriptions keeps this connection in step; "Detach" leaves it a plain one.
// Hidden when no updater answers. "(auto)" (12.14) carries its subscription's id in the VPN setting's user-name: when the
// updater has that subscription, the banner says the automatic choice rewrites the connection, and offers no Detach.
class PNV_WIDGETS_EXPORT PnvManagedBanner : public KMessageWidget
{
    Q_OBJECT
public:
    explicit PnvManagedBanner(QWidget *parent = nullptr);
    void check(const QString &service, const NMStringMap &data, const QString &userName = QString());

private:
    void managed();

    QString m_service, m_server, m_port;
    QAction *m_detach;
};
