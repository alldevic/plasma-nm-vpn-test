// SPDX-License-Identifier: MIT
// The merge (9.19) against connections held in memory: what the provider may change, what the user's changes keep.
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

#include "merge.h"
#include "pnv-profile.h"
#include "store.h"

class FakeConnections : public PnvConnections
{
public:
    QMap<QString, Connection> all;
    QMap<QString, QString> services;
    int next = 0;

    std::optional<Connection> find(const QString &uuid) override
    {
        return all.contains(uuid) ? std::optional<Connection>(all.value(uuid)) : std::nullopt;
    }
    QString create(const QString &service, const QString &name, const NMStringMap &data, const NMStringMap &secrets,
                   QString *, const QString &userName) override
    {
        const QString uuid = QStringLiteral("uuid-%1").arg(next++);
        all.insert(uuid, {name, data, secrets, false, userName});
        services.insert(uuid, service);
        return uuid;
    }
    bool update(const QString &uuid, const QString &name, const NMStringMap &data, const NMStringMap &secrets,
                QString *, const QString &userName) override
    {
        if (!userName.isEmpty())
            all[uuid].userName = userName;
        all[uuid].name = name;
        all[uuid].data = data;
        all[uuid].secrets = secrets;
        return true;
    }
    void remove(const QString &uuid) override
    {
        all.remove(uuid);
    }
};

static QJsonObject server(const QString &identity, const QString &remark, int port, const QString &password,
                          const QJsonObject &extra = {})
{
    QJsonObject data{{QStringLiteral("server"), QStringLiteral("h.example")}, {QStringLiteral("ports"), QString::number(port)}};
    for (auto it = extra.begin(); it != extra.end(); ++it)
        data.insert(it.key(), it.value());
    return {{QStringLiteral("identity"), identity},
            {QStringLiteral("remark"), remark},
            {QStringLiteral("service"), QStringLiteral(PNV_SERVICE_HYSTERIA2)},
            {QStringLiteral("data"), data},
            {QStringLiteral("secrets"), QJsonObject{{QStringLiteral("password"), password}}}};
}

class TestMerge : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;

    static QString uuidOf(const PnvSubscriptionState &s, const QString &identity)
    {
        return s.managed.value(identity).toObject().value(QStringLiteral("uuid")).toString();
    }

    static PnvSubscriptionState started(FakeConnections &nm)
    {
        PnvSubscriptionState s;
        s.title = QStringLiteral("Bench");
        s.defaults = QJsonObject{{QStringLiteral("kill-switch"), true}, {QStringLiteral("dns"), QStringLiteral("203.0.113.1")}};
        for (int i = 0; i < 12; i++)
            s.servers.append(server(QStringLiteral("id%1").arg(i), QStringLiteral("S%1").arg(i), 443, QStringLiteral("pw")));
        pnvMerge(s, nm, true);
        return s;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    }

    void firstPick()
    {
        FakeConnections nm;
        const PnvSubscriptionState s = started(nm);
        QCOMPARE(s.chosen.size(), PnvFirstPick);
        QCOMPARE(nm.all.size(), PnvFirstPick);
        const auto c = nm.all.value(uuidOf(s, QStringLiteral("id0")));
        QCOMPARE(c.name, QStringLiteral("Bench – S0"));
        QCOMPARE(c.data.value(QStringLiteral("kill-switch")), QStringLiteral("yes"));
        QCOMPARE(c.data.value(QStringLiteral("password-flags")), QStringLiteral("0"));
        QCOMPARE(c.secrets.value(QStringLiteral("password")), QStringLiteral("pw"));
        QVERIFY(s.fresh.isEmpty());
    }

    void providerAndUserChanges()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        const QString a = uuidOf(s, QStringLiteral("id0")), b = uuidOf(s, QStringLiteral("id1"));
        // The user's DNS and name on a; the provider moves a's port, turns b's TLS check off.
        nm.all[a].data.insert(QStringLiteral("dns"), QStringLiteral("9.9.9.9"));
        nm.all[a].name = QStringLiteral("My server");
        s.servers[0] = server(QStringLiteral("id0"), QStringLiteral("S0 renamed"), 8443, QStringLiteral("pw"));
        s.servers[1] = server(QStringLiteral("id1"), QStringLiteral("S1"), 443, QStringLiteral("pw"),
                              {{QStringLiteral("tls-insecure"), QStringLiteral("yes")}});
        pnvMerge(s, nm, false);
        QCOMPARE(nm.all[a].data.value(QStringLiteral("ports")), QStringLiteral("8443"));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("dns")), QStringLiteral("9.9.9.9"));
        QCOMPARE(nm.all[a].name, QStringLiteral("My server"));
        QVERIFY(!nm.all[b].data.contains(QStringLiteral("tls-insecure")));
        QVERIFY(s.notices.contains(QJsonObject{{QStringLiteral("uuid"), b}, {QStringLiteral("key"), QStringLiteral("tls-insecure")}}));
    }

    void renamedByTheProvider()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        s.servers[2] = server(QStringLiteral("id2"), QStringLiteral("S2 Amsterdam"), 443, QStringLiteral("pw"));
        pnvMerge(s, nm, false);
        QCOMPARE(nm.all[uuidOf(s, QStringLiteral("id2"))].name, QStringLiteral("Bench – S2 Amsterdam"));
    }

    void heldKey()
    {
        FakeConnections nm;
        PnvSubscriptionState s;
        s.servers.append(server(QStringLiteral("r"), QStringLiteral("R"), 443, QStringLiteral("pw"),
                                {{QStringLiteral("reality-pbk"), QStringLiteral("old")}}));
        pnvMerge(s, nm, true);
        s.servers[0] = server(QStringLiteral("r"), QStringLiteral("R"), 443, QStringLiteral("pw"),
                              {{QStringLiteral("reality-pbk"), QStringLiteral("new")}});
        pnvMerge(s, nm, false);
        QCOMPARE(nm.all.first().data.value(QStringLiteral("reality-pbk")), QStringLiteral("old"));
        QCOMPARE(s.notices.size(), 1);
    }

    void defaultsChange()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        const QString a = uuidOf(s, QStringLiteral("id0")), b = uuidOf(s, QStringLiteral("id1"));
        nm.all[b].data.insert(QStringLiteral("routing"), QStringLiteral("blocked"));
        s.defaults.insert(QStringLiteral("routing"), QStringLiteral("except-ru"));
        pnvMerge(s, nm, false);
        QCOMPARE(nm.all[a].data.value(QStringLiteral("routing")), QStringLiteral("except-ru"));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("schema")), QStringLiteral("3"));
        QCOMPARE(nm.all[b].data.value(QStringLiteral("routing")), QStringLiteral("blocked"));
    }

    void missingDeletedAndNew()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        const QString gone = uuidOf(s, QStringLiteral("id3")), up = uuidOf(s, QStringLiteral("id4"));
        nm.all[up].active = true;
        nm.remove(uuidOf(s, QStringLiteral("id5"))); // the user deleted it
        QJsonArray next;
        for (const QJsonValue &v : std::as_const(s.servers))
            if (v[QStringLiteral("identity")] != QLatin1String("id3") && v[QStringLiteral("identity")] != QLatin1String("id4"))
                next.append(v);
        next.append(server(QStringLiteral("id99"), QStringLiteral("New"), 443, QStringLiteral("pw")));
        s.servers = next;
        for (int round = 1; round <= PnvMissingBeforeRemoval; round++) {
            pnvMerge(s, nm, false);
            QCOMPARE(nm.all.contains(gone), round < PnvMissingBeforeRemoval);
        }
        QVERIFY(nm.all.contains(up)); // never while it is connected
        QVERIFY(s.tombstones.contains(QStringLiteral("id5")) && !s.chosen.contains(QStringLiteral("id5")));
        QCOMPARE(s.fresh, QStringList{QStringLiteral("id99")});
        QVERIFY(s.managed.value(QStringLiteral("id99")).isUndefined());
    }

    void emptyIsNotMissing()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        s.servers = {};
        for (int i = 0; i < 5; i++)
            pnvMerge(s, nm, false);
        QCOMPARE(nm.all.size(), PnvFirstPick);
    }

    void keptWhenSkipped()
    {
        // A package removed, or the provider narrowing a server to some subnets: kept, the narrowing shown.
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        QJsonArray next;
        for (const QJsonValue &v : std::as_const(s.servers))
            if (v[QStringLiteral("identity")] != QLatin1String("id6") && v[QStringLiteral("identity")] != QLatin1String("id7"))
                next.append(v);
        s.servers = next;
        s.skipped = QJsonArray{QJsonObject{{QStringLiteral("reason"), QStringLiteral("not-installed")}, {QStringLiteral("remark"), QStringLiteral("S6")}},
                               QJsonObject{{QStringLiteral("reason"), QStringLiteral("not-default")}, {QStringLiteral("remark"), QStringLiteral("S7")}}};
        for (int i = 0; i < PnvMissingBeforeRemoval + 1; i++)
            pnvMerge(s, nm, false);
        QVERIFY(nm.all.contains(uuidOf(s, QStringLiteral("id6"))) && nm.all.contains(uuidOf(s, QStringLiteral("id7"))));
        QVERIFY(s.notices.contains(QJsonObject{{QStringLiteral("uuid"), uuidOf(s, QStringLiteral("id7"))},
                                               {QStringLiteral("key"), QStringLiteral("allowed-ips")}}));
    }

    void protectionIsNeverTheProviders()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        s.servers[0] = server(QStringLiteral("id0"), QStringLiteral("S0"), 443, QStringLiteral("pw"),
                              {{QStringLiteral("kill-switch"), QStringLiteral("no")}, {QStringLiteral("dns"), QStringLiteral("8.8.8.8")}});
        pnvMerge(s, nm, false);
        const auto c = nm.all.value(uuidOf(s, QStringLiteral("id0")));
        QCOMPARE(c.data.value(QStringLiteral("kill-switch")), QStringLiteral("yes"));
        QCOMPARE(c.data.value(QStringLiteral("dns")), QStringLiteral("203.0.113.1"));
    }

    void rotatedCredential()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        const QString a = uuidOf(s, QStringLiteral("id0"));
        s.servers[0] = server(QStringLiteral("id0-rotated"), QStringLiteral("S0"), 443, QStringLiteral("pw2"));
        pnvMerge(s, nm, false);
        QCOMPARE(uuidOf(s, QStringLiteral("id0-rotated")), a);
        QCOMPARE(nm.all[a].secrets.value(QStringLiteral("password")), QStringLiteral("pw2"));
    }

    void autoWrite()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        QVERIFY(pnvAutoWrite(s, nm, QStringLiteral("id0"), s.servers[0].toObject(), QStringLiteral("Bench (auto)")));
        const QString a = s.autoUuid;
        QCOMPARE(nm.all[a].name, QStringLiteral("Bench (auto)"));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("kill-switch")), QStringLiteral("yes"));
        // Its marker (12.14), put back by the next rewrite when an older editor dropped it.
        QCOMPARE(nm.all[a].userName, QStringLiteral("pnv-auto:") + s.id);
        nm.all[a].userName.clear();
        QVERIFY(pnvAutoWrite(s, nm, QStringLiteral("id0"), s.servers[0].toObject(), {}));
        QCOMPARE(nm.all[a].userName, QStringLiteral("pnv-auto:") + s.id);
        // The user's own keys and name stay; the server-bound ones are the new server's, as one set.
        nm.all[a].name = QStringLiteral("Mine");
        nm.all[a].data.insert(QStringLiteral("allow-lan"), QStringLiteral("no"));
        nm.all[a].data.insert(QStringLiteral("obfs-password"), QStringLiteral("edited"));
        s.servers[1] = server(QStringLiteral("id1"), QStringLiteral("S1"), 8443, QStringLiteral("pw1"));
        QVERIFY(pnvAutoWrite(s, nm, QStringLiteral("id1"), s.servers[1].toObject(), {}));
        QCOMPARE(s.autoUuid, a);
        QCOMPARE(s.autoIdentity, QStringLiteral("id1"));
        QCOMPARE(nm.all[a].name, QStringLiteral("Mine"));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("allow-lan")), QStringLiteral("no"));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("ports")), QStringLiteral("8443"));
        QVERIFY(!nm.all[a].data.contains(QStringLiteral("obfs-password")));
        QCOMPARE(nm.all[a].secrets.value(QStringLiteral("password")), QStringLiteral("pw1"));
        // Never while it is up; never a set the validators refuse.
        nm.all[a].active = true;
        QVERIFY(!pnvAutoWrite(s, nm, QStringLiteral("id0"), s.servers[0].toObject(), {}));
        QCOMPARE(s.autoIdentity, QStringLiteral("id1"));
        nm.all[a].active = false;
        QVERIFY(!pnvAutoWrite(s, nm, QStringLiteral("id2"),
                              server(QStringLiteral("id2"), QStringLiteral("S2"), 0, QStringLiteral("pw")), {}));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("ports")), QStringLiteral("8443"));
    }

    void autoNeverWeaker()
    {
        FakeConnections nm;
        PnvSubscriptionState s = started(nm);
        QVERIFY(pnvAutoWrite(s, nm, QStringLiteral("id0"), s.servers[0].toObject(), QStringLiteral("Bench (auto)")));
        const QString a = s.autoUuid;
        // A relaxed certificate check, from any server, and a changed pin of its own: held back with a notice.
        QVERIFY(!pnvAutoWrite(s, nm, QStringLiteral("id1"),
                              server(QStringLiteral("id1"), QStringLiteral("S1"), 443, QStringLiteral("pw"),
                                     {{QStringLiteral("tls-insecure"), QStringLiteral("yes")}}), {}));
        QVERIFY(s.notices.contains(QJsonObject{{QStringLiteral("uuid"), a}, {QStringLiteral("key"), QStringLiteral("tls-insecure")}}));
        nm.all[a].data.insert(QStringLiteral("tls-pin-sha256"), QString(64, QLatin1Char('a')));
        QVERIFY(!pnvAutoWrite(s, nm, QStringLiteral("id0"),
                              server(QStringLiteral("id0"), QStringLiteral("S0"), 443, QStringLiteral("pw"),
                                     {{QStringLiteral("tls-pin-sha256"), QString(64, QLatin1Char('b'))}}), {}));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("tls-pin-sha256")), QString(64, QLatin1Char('a')));
        // Where the user keeps a secret stays: one not kept with the profile is not written.
        nm.all[a].data.remove(QStringLiteral("tls-pin-sha256"));
        nm.all[a].data.insert(QStringLiteral("password-flags"), QStringLiteral("1"));
        nm.all[a].secrets.clear();
        QVERIFY(pnvAutoWrite(s, nm, QStringLiteral("id1"), server(QStringLiteral("id1"), QStringLiteral("S1"), 8443, QStringLiteral("pw1")), {}));
        QCOMPARE(nm.all[a].data.value(QStringLiteral("password-flags")), QStringLiteral("1"));
        QVERIFY(!nm.all[a].secrets.contains(QStringLiteral("password")));
        // Gone from NM: never made again without a name.
        nm.all.remove(a);
        const int made = nm.next;
        QVERIFY(!pnvAutoWrite(s, nm, QStringLiteral("id1"), s.servers[1].toObject(), {}));
        QCOMPARE(nm.next, made);
    }
};

QTEST_GUILESS_MAIN(TestMerge)
#include "test_merge.moc"
