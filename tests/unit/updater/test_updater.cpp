// SPDX-License-Identifier: MIT
// The updater's core (9.18): its state file, the HWID, what a fetch's failure says, and a response into a state.
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "explain.h"
#include "pnv-banners.h"
#include "parse.h"
#include "store.h"

class TestUpdater : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        qputenv("XDG_STATE_HOME", dir.path().toUtf8());
    }

    void stateIsTheUsersOwn()
    {
        PnvSubscriptionStore store;
        QVERIFY(store.load());
        PnvSubscriptionState &s = store.add(QStringLiteral("https://panel.example/sub/secret"));
        const QString id = s.id, hwid = s.hwidId;
        QCOMPARE(hwid.size(), 32);
        QVERIFY(store.save());
        QFile file(PnvSubscriptionStore::path());
        QCOMPARE(file.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
        PnvSubscriptionStore again;
        QVERIFY(again.load());
        QCOMPARE(again.find(id)->url, QStringLiteral("https://panel.example/sub/secret"));
        // The HWID stays until it is reset.
        QCOMPARE(again.find(id)->hwidId, hwid);
        QVERIFY(PnvSubscriptionStore::newHwid() != hwid);
    }

    void refusedUrls()
    {
        QVERIFY(pnvRefuseUrl(QStringLiteral("https://panel.example/sub/x")).isEmpty());
        QVERIFY(!pnvRefuseUrl(QStringLiteral("http://panel.example/sub/x")).isEmpty());
        QVERIFY(pnvRefuseUrl(QStringLiteral("happ://crypt2/AAAA")).contains(QLatin1String("Happ")));
        QVERIFY(!pnvRefuseUrl(QStringLiteral("panel.example")).isEmpty());
    }

    void explained()
    {
        PnvSubscriptionState s;
        PnvFetchAnswer a;
        a.status = 404;
        a.headers.insert(QStringLiteral("x-hwid-active"), QStringLiteral("true"));
        QVERIFY(pnvExplainFetch(a, s, false).contains(QLatin1String("HWID")));
        s.hwid = true;
        QVERIFY(!pnvExplainFetch(a, s, false).contains(QLatin1String("HWID")));
        PnvFetchAnswer blocked;
        blocked.reason = QStringLiteral("blocked");
        QVERIFY(pnvExplainFetch(blocked, s, false).contains(QLatin1String("kill switch")));
        PnvFetchAnswer direct;
        direct.reason = QStringLiteral("transport");
        direct.path = QStringLiteral("direct");
        QVERIFY(pnvExplainFetch(direct, s, true).contains(QLatin1String("Connect a VPN")));
        PnvFetchAnswer ok;
        ok.status = 200;
        QVERIFY(pnvExplainFetch(ok, s, false).isEmpty());
    }

    void bannersNamingApplications()
    {
        // 12.13: the ids after the fixed text stay as they are.
        QCOMPARE(pnvBannerText(QStringLiteral(PNV_BANNER_UNFOLLOWED "org.telegram.desktop, opera")),
                 QStringLiteral("Not followed, so they follow the routing mode: org.telegram.desktop, opera"));
        QVERIFY(pnvBannerText(QStringLiteral(PNV_BANNER_NEWLY_DIRECT "opera")).endsWith(QLatin1String(": opera")));
        // 12.13b: each application's status.
        QCOMPARE(pnvBannerText(QStringLiteral(PNV_BANNER_STATUS "firefox-esr: followed (2); flatpak:im.riot.Riot: not "
                                                                "running; org.telegram.desktop: cannot be followed")),
                 QStringLiteral("Applications: firefox-esr: followed (2 units); flatpak:im.riot.Riot: not running; "
                                "org.telegram.desktop: cannot be followed"));
    }

    void responseIntoState()
    {
        QFile f(QStringLiteral(PNV_SOURCE_DIR "/tests/unit/data/subscriptions/marzban.txt"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        PnvSubscriptionState s;
        QString error;
        const QMap<QString, QString> headers{{QStringLiteral("profile-title"), QStringLiteral("base64:TWFyemJhbg==")},
                                             {QStringLiteral("profile-update-url"), QStringLiteral("https://new.example/sub")},
                                             {QStringLiteral("profile-update-interval"), QStringLiteral("400")}};
        QVERIFY2(pnvApplyResponse(s, f.readAll(), headers, &error, QStringLiteral(PNV_SOURCE_DIR "/tests/unit/data/share")),
                 qPrintable(error));
        QCOMPARE(s.title, QStringLiteral("Marzban"));
        QCOMPARE(s.updateHours, 168);
        QCOMPARE(s.otherUrls, QStringList{QStringLiteral("https://new.example/sub")});
        QCOMPARE(s.servers.size() + s.skipped.size(), 6);
        // A refused response leaves the servers as they were.
        const auto before = s.servers;
        QVERIFY(!pnvApplyResponse(s, "hello", {}, &error));
        QCOMPARE(s.servers, before);
    }
};

QTEST_GUILESS_MAIN(TestUpdater)
#include "test_updater.moc"
