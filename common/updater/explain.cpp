// SPDX-License-Identifier: MIT
#include "explain.h"

#include <KLocalizedString>
#include <QRegularExpression>
#include <QUrl>

#include "pnv-banners.h"
#include "store.h"

QString pnvRefuseUrl(const QString &url)
{
    const QUrl u(url.trimmed(), QUrl::StrictMode);

    if (url.trimmed().startsWith(QLatin1String("happ://"), Qt::CaseInsensitive))
        return i18nc("@info", "This is Happ's own encrypted link, which only Happ can read. Ask the provider for the "
                              "subscription's https:// address.");
    if (!u.isValid() || u.host().isEmpty())
        return i18nc("@info", "This is not a subscription address.");
    if (u.scheme() != QLatin1String("https"))
        return i18nc("@info", "Only https:// addresses are taken: over http:// your provider would see the "
                              "subscription and every server in it.");
    return {};
}

QString pnvExplainFetch(const PnvFetchAnswer &a, const PnvSubscriptionState &s, bool first)
{
    if (a.reason == QLatin1String("blocked"))
        return i18nc("@info", "A kill switch block cuts this computer off and no VPN is up: clear the block, or "
                              "connect a VPN, to update the subscription.");
    if (a.reason == QLatin1String("refused"))
        return i18nc("@info", "The address was refused: subscriptions are fetched over https:// from public hosts "
                              "only, redirects included.");
    if (a.reason == QLatin1String("too-large"))
        return i18nc("@info", "The panel's answer is larger than 5 MB.");
    if (a.reason == QLatin1String("socket"))
        return i18nc("@info", "The fetch service did not answer (plasma-nm-vpn-fetch).");
    if (a.reason == QLatin1String("transport") && a.path != QLatin1String("tunnel") && first)
        return i18nc("@info", "The panel cannot be reached directly, which happens when it is blocked. Connect a VPN, "
                              "then update; or paste a response you saved.");
    if (!a.reason.isEmpty())
        return i18nc("@info", "The panel could not be reached: %1", a.error);
    if (a.status == 404 && !s.hwid && (a.headers.contains(QStringLiteral("x-hwid-active"))
                                       || a.headers.contains(QStringLiteral("x-hwid-not-supported")) || first))
        return i18nc("@info", "The panel answered “not found”. Panels with a device limit answer so without a device "
                              "ID: turn on “Send a device ID (HWID)” for this subscription.");
    if (a.headers.value(QStringLiteral("x-hwid-max-devices-reached")) == QLatin1String("true")
        || a.headers.value(QStringLiteral("x-hwid-limit")) == QLatin1String("true"))
        return i18nc("@info", "The panel's device limit is reached: remove a device in your account, or ask the "
                              "provider.");
    if (a.status != 200)
        return i18nc("@info", "The panel answered with HTTP status %1.", a.status);
    return {};
}

QString pnvBannerText(const QString &line)
{
    if (line == QLatin1String(PNV_BANNER_IPV6_OFF))
        return i18nc("@info", "IPv6 is off for this connection: the VPN server does not reach IPv6.");
    if (line == QLatin1String(PNV_BANNER_ROUTING_FULL))
        return i18nc("@info", "Routing is off for now: the list is not ready, so all traffic goes through the VPN.");
    if (line == QLatin1String(PNV_BANNER_RESOLVER_DOWN))
        return i18nc("@info", "Domain rules are off for now: all traffic goes through the VPN, with the profile's DNS.");
    if (line == QLatin1String(PNV_BANNER_NO_QUERIES))
        return i18nc("@info", "Domain rules see no DNS queries: sites an application resolves by itself follow the "
                              "address lists only.");
    if (line == QLatin1String(PNV_BANNER_APPS_SHARED))
        return i18nc("@info", "Applications in your lists are ignored: this connection is for all users.");
    if (line == QLatin1String(PNV_BANNER_APPS_CAP))
        return i18nc("@info", "Too many applications to follow: new ones follow the routing mode.");
    if (line == QLatin1String(PNV_BANNER_FORCED_UNSURE))
        return i18nc("@info", "For now it is not possible to tell applications apart: every application you started "
                              "goes through the VPN, even to sites that normally go directly.");
    if (line == QLatin1String(PNV_BANNER_FORCED_BLOCKED))
        return i18nc("@info", "Applications you send through the VPN stay blocked until you connect again or press "
                              "Clear.");
    if (line.startsWith(QLatin1String(PNV_BANNER_STATUS))) {
        QStringList out;
        for (const QString &entry : line.mid(QLatin1String(PNV_BANNER_STATUS).size()).split(QStringLiteral("; "))) {
            const qsizetype colon = entry.lastIndexOf(QStringLiteral(": "));
            const QString id = entry.left(colon), state = entry.mid(colon + 2);
            static const QRegularExpression followed(QStringLiteral("^followed \\((\\d+)\\)$"));
            const QRegularExpressionMatch m = followed.match(state);
            if (colon < 0)
                out << entry;
            else if (m.hasMatch())
                out << i18ncp("@info %2 an application's id", "%2: followed (%1 unit)", "%2: followed (%1 units)",
                              m.captured(1).toInt(), id);
            else if (state == QLatin1String("not running"))
                out << i18nc("@info %1 an application's id", "%1: not running", id);
            else if (state == QLatin1String("cannot be followed"))
                out << i18nc("@info %1 an application's id", "%1: cannot be followed", id);
            else
                out << entry;
        }
        return i18nc("@info %1 each application's status", "Applications: %1", out.join(QStringLiteral("; ")));
    }
    if (line.startsWith(QLatin1String(PNV_BANNER_UNFOLLOWED)))
        return i18nc("@info %1 applications' ids", "Not followed, so they follow the routing mode: %1",
                     line.mid(QLatin1String(PNV_BANNER_UNFOLLOWED).size()));
    if (line.startsWith(QLatin1String(PNV_BANNER_NEWLY_DIRECT)))
        return i18nc("@info %1 applications' ids", "Followed into a unit of another name, so they now go directly for "
                                                   "every site: %1",
                     line.mid(QLatin1String(PNV_BANNER_NEWLY_DIRECT).size()));
    if (line == QLatin1String(PNV_BANNER_SET_FULL))
        return i18nc("@info", "Too many addresses for the domain rules: all traffic goes through the VPN until you "
                              "reconnect.");
    return line;
}
