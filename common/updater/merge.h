// SPDX-License-Identifier: MIT
// The subscription's servers into the connections the user chose (9.19). Only connections whose UUIDs are in the
// subscription's own state are touched; a value the user changed is kept, told apart from the provider's by a record
// of what was last written; a relaxed TLS check or a changed key is held back and shown, never applied silently.
#pragma once

#include <QJsonObject>
#include <QString>

#include <NetworkManagerQt/GenericTypes>

#include <optional>

struct PnvSubscriptionState;

// NetworkManager as the merge sees it, so that it can be tested without one.
class PnvConnections
{
public:
    struct Connection {
        QString name;
        NMStringMap data, secrets;
        bool active = false;
        QString userName; // the VPN setting's user-name: "(auto)"'s marker (12.14)
    };
    virtual ~PnvConnections() = default;
    virtual std::optional<Connection> find(const QString &uuid) = 0;
    // A new user-owned connection, autoconnect off; its UUID, empty on failure (error says why).
    // userName: the VPN setting's user-name, written when not empty.
    virtual QString create(const QString &service, const QString &name, const NMStringMap &data, const NMStringMap &secrets,
                           QString *error, const QString &userName = QString()) = 0;
    virtual bool update(const QString &uuid, const QString &name, const NMStringMap &data, const NMStringMap &secrets,
                        QString *error, const QString &userName = QString()) = 0;
    virtual void remove(const QString &uuid) = 0;
};

// A server missing from this many fetches in a row is removed, never while its connection is up.
constexpr int PnvMissingBeforeRemoval = 3;
// The servers picked at a subscription's first fetch.
constexpr int PnvFirstPick = 10;

// After a fetch that gave servers. first: the subscription's first fetch, which picks the first ones.
void pnvMerge(PnvSubscriptionState &s, PnvConnections &nm, bool first);
// The automatic choice (11.17): the "(auto)" connection, made (named label, the user's keys from the defaults) or
// rewritten (its own name and user's keys kept) for the server: the server-bound keys and secrets as one validated
// set, never while it is activating, active or blocked, never weaker than it is (a relaxed certificate check, a
// changed key of its server: a notice instead), with the user's choice of where secrets are kept; a new one only
// with a label. False: not written.
bool pnvAutoWrite(PnvSubscriptionState &s, PnvConnections &nm, const QString &identity, const QJsonObject &server,
                  const QString &label);
// "(auto)"'s marker in its VPN setting's user-name (12.14): display only, for the editor, never matched on.
QString pnvAutoMarker(const PnvSubscriptionState &s);
// A kill switch block stands for the profile (guard-status names it).
bool pnvBlocked(const QString &uuid, const QString &status = QStringLiteral("/run/plasma-nm-vpn/guard-status"));
// The subscription's defaults as vpn.data keys (the mode, the user's lists expanded, the protection keys, DNS).
NMStringMap pnvDefaultsData(const QJsonObject &defaults, const QString &service);
