// SPDX-License-Identifier: MIT
#include "routinglists.h"

#include <KLocalizedString>
#include <algorithm>
#include <NetworkManagerQt/Connection>
#include <NetworkManagerQt/ConnectionSettings>
#include <NetworkManagerQt/Settings>
#include <NetworkManagerQt/VpnSetting>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include "messages.h"
#include "pnv-profile.h"

static const QString Lists = QStringLiteral("routing-lists");
static const char ServicePrefix[] = "org.freedesktop.NetworkManager.pnv.";

QString PnvRoutingLists::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/plasma-nm-vpn/routing-lists.json");
}

static QStringList strings(const QJsonValue &value)
{
    QStringList out;
    for (const QJsonValue &v : value.toArray())
        if (v.isString())
            out.append(v.toString());
    return out;
}

QList<PnvRoutingList> PnvRoutingLists::load(QString *error)
{
    QFile file(path());
    QList<PnvRoutingList> lists;

    if (!file.exists())
        return lists;
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024) {
        if (error)
            *error = file.errorString();
        return lists;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    // Version 2 holds applications (10.21), version 3 forced ones (11.14), version 4 Flatpak's (12.12): an older
    // release refuses the file rather than drop them on a save.
    const int version = doc.isObject() ? doc.object().value(QStringLiteral("version")).toInt() : 0;
    if (version < 1 || version > PNV_USER_LISTS_VERSION) {
        if (error)
            *error = QStringLiteral("%1 is not a list file of version 1 to %2").arg(path()).arg(PNV_USER_LISTS_VERSION);
        return lists;
    }
    for (const QJsonValue &v : doc.object().value(QStringLiteral("lists")).toArray()) {
        const QJsonObject o = v.toObject();
        PnvRoutingList list;
        list.name = o.value(QStringLiteral("name")).toString();
        list.direct = o.value(QStringLiteral("purpose")).toString() != QLatin1String("proxied");
        list.domains = strings(o.value(QStringLiteral("domains")));
        list.subnets = strings(o.value(QStringLiteral("subnets")));
        list.apps = strings(o.value(QStringLiteral("apps")));
        if (!list.name.isEmpty())
            lists.append(list);
    }
    return lists;
}

QByteArray PnvRoutingLists::toJson(const QList<PnvRoutingList> &lists)
{
    QJsonArray array;
    int version = 1;
    for (const PnvRoutingList &list : lists) {
        QJsonObject o{{QStringLiteral("name"), list.name},
                      {QStringLiteral("purpose"), list.direct ? QStringLiteral("direct") : QStringLiteral("proxied")},
                      {QStringLiteral("domains"), QJsonArray::fromStringList(list.domains)},
                      {QStringLiteral("subnets"), QJsonArray::fromStringList(list.subnets)}};
        if (!list.apps.isEmpty()) {
            o.insert(QStringLiteral("apps"), QJsonArray::fromStringList(list.apps));
            version = std::max(version, list.direct ? 2 : 3);
            for (const QString &a : list.apps)
                if (a.startsWith(QLatin1String(PNV_FLATPAK)))
                    version = 4;
        }
        array.append(o);
    }
    // The lowest version that holds the lists, so that an older release still reads what it can honor.
    return QJsonDocument(QJsonObject{{QStringLiteral("version"), version}, {QStringLiteral("lists"), array}}).toJson();
}

static QStringList strv(const char *const *items)
{
    QStringList out;
    for (; items && *items; items++)
        out.append(QString::fromUtf8(*items));
    return out;
}

bool PnvRoutingLists::parse(const QByteArray &text, QList<PnvRoutingList> *lists, QString *error)
{
    g_auto(PnvUserListsVerdict) verdict = {};
    g_autoptr(GPtrArray) parsed = pnv_user_lists_parse(text.constData(), text.size(), &verdict);

    if (!parsed) {
        const QString which = i18nc("@info the position of a list in a file", "list %1", verdict.list + 1);
        switch (verdict.error) {
        case PNV_USER_LISTS_TOO_LARGE:
            *error = i18nc("@info", "The file is larger than %1 MiB.", PNV_USER_LISTS_MAX_SIZE >> 20);
            break;
        case PNV_USER_LISTS_TOO_DEEP:
        case PNV_USER_LISTS_NOT_JSON:
        case PNV_USER_LISTS_NOT_LISTS:
            *error = i18nc("@info", "The file is not an export of routing lists, or it was altered.");
            break;
        case PNV_USER_LISTS_NEWER:
            *error = i18nc("@info", "The file was exported by a newer version of plasma-nm-vpn.");
            break;
        case PNV_USER_LISTS_TOO_MANY:
            *error = i18nc("@info", "The file has more than %1 lists.", PNV_USER_LISTS_MAX);
            break;
        case PNV_USER_LISTS_BAD_NAME:
            *error = i18nc("@info", "In the file, %1 has an empty name, one longer than 64 characters or one with a "
                                    "comma.", which);
            break;
        case PNV_USER_LISTS_SAME_NAME:
            *error = i18nc("@info", "In the file, %1 has the name of an earlier list.", which);
            break;
        case PNV_USER_LISTS_APP_BOTH:
            *error = i18nc("@info", "In the file, %1 has an application that another list sends the other way.", which);
            break;
        default:
            *error = pnvProblemMessage(verdict.problem,
                                       g_strcmp0(verdict.problem.key, "direct-domains") == 0
                                           ? i18nc("@label", "In the file, %1, domains", which)
                                       : g_strcmp0(verdict.problem.key, "direct-apps") == 0
                                           ? i18nc("@label", "In the file, %1, applications", which)
                                           : i18nc("@label", "In the file, %1, addresses and subnets", which));
            break;
        }
        return false;
    }
    lists->clear();
    for (guint i = 0; i < parsed->len; i++) {
        const PnvUserList *l = static_cast<const PnvUserList *>(parsed->pdata[i]);
        lists->append({QString::fromUtf8(l->name), bool(l->direct), strv(l->domains), strv(l->subnets), strv(l->apps)});
    }
    return true;
}

static QString freeName(const QString &name, const QList<PnvRoutingList> &lists)
{
    for (int n = 2;; n++) {
        const QString suffix = QStringLiteral(" (%1)").arg(n);
        const QString candidate = name.left(64 - suffix.size()) + suffix;
        if (std::none_of(lists.cbegin(), lists.cend(), [&](const PnvRoutingList &l) { return l.name == candidate; }))
            return candidate;
    }
}

QList<PnvRoutingList> PnvRoutingLists::merge(const QList<PnvRoutingList> &current, const QList<PnvRoutingList> &imported,
                                             bool replace, QList<QPair<QString, QString>> *renamed)
{
    if (replace)
        return imported;
    QList<PnvRoutingList> out = current;
    for (PnvRoutingList list : imported) {
        auto same = std::find_if(out.begin(), out.end(), [&](const PnvRoutingList &l) { return l.name == list.name; });
        if (same == out.end()) {
            out.append(list);
        } else if (same->direct == list.direct) {
            for (const QString &d : std::as_const(list.domains))
                if (!same->domains.contains(d))
                    same->domains.append(d);
            for (const QString &s : std::as_const(list.subnets))
                if (!same->subnets.contains(s))
                    same->subnets.append(s);
            for (const QString &a : std::as_const(list.apps))
                if (!same->apps.contains(a))
                    same->apps.append(a);
        } else {
            const QString name = freeName(list.name, out);
            if (renamed)
                renamed->append({list.name, name});
            list.name = name;
            out.append(list);
        }
    }
    return out;
}

bool PnvRoutingLists::save(const QList<PnvRoutingList> &lists, QString *error)
{
    QDir().mkpath(QFileInfo(path()).path());
    QSaveFile file(path());
    // The entries are the user's own: no one else on the machine reads them from here.
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(toJson(lists)) < 0 || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

QStringList PnvRoutingLists::entryKeys(bool domains)
{
    QStringList keys{QStringLiteral("direct-subnets"), QStringLiteral("proxied-subnets"), QStringLiteral("direct-apps"),
                     QStringLiteral("proxied-apps")};
    if (domains)
        keys << QStringLiteral("direct-domains") << QStringLiteral("proxied-domains");
    return keys;
}

QStringList PnvRoutingLists::split(const QString &value)
{
    QStringList out;
    for (const QString &item : value.split(QLatin1Char(',')))
        if (!item.trimmed().isEmpty())
            out.append(item.trimmed());
    return out;
}

QStringList PnvRoutingLists::names(const NMStringMap &data)
{
    return split(data.value(Lists));
}

NMStringMap PnvRoutingLists::expand(const QList<PnvRoutingList> &lists, const QStringList &names, bool domains)
{
    QHash<QString, QStringList> entries;

    for (const PnvRoutingList &list : lists) {
        if (!names.contains(list.name))
            continue;
        const QString side = list.direct ? QStringLiteral("direct") : QStringLiteral("proxied");
        QStringList &subnets = entries[side + QStringLiteral("-subnets")];
        for (const QString &s : list.subnets)
            if (!subnets.contains(s))
                subnets.append(s);
        QStringList &apps = entries[side + QStringLiteral("-apps")];
        for (const QString &a : list.apps)
            if (!apps.contains(a))
                apps.append(a);
        if (!domains)
            continue;
        QStringList &found = entries[side + QStringLiteral("-domains")];
        for (const QString &d : list.domains)
            if (!found.contains(d))
                found.append(d);
    }
    NMStringMap data;
    for (const QString &key : entryKeys(domains))
        if (!entries.value(key).isEmpty())
            data.insert(key, entries.value(key).join(QStringLiteral(", ")));
    return data;
}

struct Profile {
    NetworkManager::Connection::Ptr connection;
    NetworkManager::ConnectionSettings::Ptr settings;
    NetworkManager::VpnSetting::Ptr vpn;
};

static QList<Profile> using_(const QStringList &names)
{
    QList<Profile> out;
    for (const NetworkManager::Connection::Ptr &c : NetworkManager::listConnections()) {
        NetworkManager::ConnectionSettings::Ptr s = c->settings();
        auto vpn = s->setting(NetworkManager::Setting::Vpn).staticCast<NetworkManager::VpnSetting>();
        if (!vpn || !vpn->serviceType().startsWith(QLatin1String(ServicePrefix)))
            continue;
        const QStringList used = PnvRoutingLists::names(vpn->data());
        for (const QString &n : names)
            if (used.contains(n)) {
                out.append({c, s, vpn});
                break;
            }
    }
    return out;
}

QStringList PnvRoutingLists::profilesUsing(const QStringList &names)
{
    QStringList out;
    for (const Profile &p : using_(names))
        out.append(p.settings->id());
    return out;
}

QStringList PnvRoutingLists::updateProfiles(const QList<PnvRoutingList> &lists, const QStringList &names,
                                            QStringList *skipped)
{
    QStringList known, updated;
    for (const PnvRoutingList &l : lists)
        known.append(l.name);
    for (const Profile &p : using_(names)) {
        NMStringMap data = p.vpn->data();
        const QStringList used = PnvRoutingLists::names(data);
        bool all = true;
        for (const QString &n : used)
            all = all && known.contains(n);
        if (!all) {
            if (skipped)
                skipped->append(p.settings->id());
            continue;
        }
        for (const QString &key : entryKeys(true))
            data.remove(key);
        const NMStringMap entries = expand(lists, used, true);
        for (auto it = entries.cbegin(); it != entries.cend(); ++it)
            data.insert(it.key(), it.value());
        // The schema the entries need now (AmneziaWG's domains and the applications are schema 4), as a save writes.
        {
            g_autoptr(GHashTable) t = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
            const QByteArray service = p.vpn->serviceType().toUtf8();
            for (auto it = data.cbegin(); it != data.cend(); ++it)
                if (it.key() != QLatin1String("schema"))
                    g_hash_table_insert(t, g_strdup(it.key().toUtf8().constData()), g_strdup(it.value().toUtf8().constData()));
            const guint needed = pnv_profile_schema_needed(service.constData(), t);
            if (needed > data.value(QStringLiteral("schema"), QStringLiteral("1")).toUInt())
                data.insert(QStringLiteral("schema"), QString::number(needed));
        }
        p.vpn->setData(data);
        NMVariantMapMap map = p.settings->toMap();
        // Update replaces the profile whole: its secrets stored in NM come along, or they would be dropped.
        QDBusPendingReply<NMVariantMapMap> secrets = p.connection->secrets(QStringLiteral("vpn"));
        secrets.waitForFinished();
        if (secrets.isValid() && secrets.value().contains(QStringLiteral("vpn"))) {
            QVariantMap vpn = map.value(QStringLiteral("vpn"));
            const QVariantMap stored = secrets.value().value(QStringLiteral("vpn"));
            if (stored.contains(QStringLiteral("secrets")))
                vpn.insert(QStringLiteral("secrets"), stored.value(QStringLiteral("secrets")));
            map.insert(QStringLiteral("vpn"), vpn);
        }
        QDBusPendingReply<> reply = p.connection->update(map);
        reply.waitForFinished();
        if (reply.isError()) {
            if (skipped)
                skipped->append(p.settings->id());
        } else {
            updated.append(p.settings->id());
        }
    }
    return updated;
}
