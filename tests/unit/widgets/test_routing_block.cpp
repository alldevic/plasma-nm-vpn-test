// SPDX-License-Identifier: MIT
// The routing group (9.15): the user's lists file, their expansion into a profile, the entries the lists do not
// explain kept, the list state shown, and the list dialog's checks; the lists' export and import (10.13);
// applications in direct lists (10.21).
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>

#include "applications.h"
#include "routingblock.h"
#include "pnv-profile.h"
#include "routinglistsdialog.h"

static const QString Hy2 = QStringLiteral(PNV_SERVICE_HYSTERIA2);
static const QString Awg = QStringLiteral(PNV_SERVICE_AMNEZIAWG);

static NMStringMap written(const PnvBlock &block)
{
    NMStringMap data;
    block.write(data);
    return data;
}

static void check(PnvBlock &block, const QStringList &names)
{
    auto *lists = block.findChild<QListWidget *>(QStringLiteral("routing-lists"));
    for (int i = 0; i < lists->count(); i++)
        if (lists->item(i)->flags() & Qt::ItemIsEnabled)
            lists->item(i)->setCheckState(names.contains(lists->item(i)->data(Qt::UserRole).toString()) ? Qt::Checked
                                                                                                         : Qt::Unchecked);
}

class TestRoutingBlock : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;
    QList<PnvRoutingList> lists{
        {QStringLiteral("Банки"), true, {QStringLiteral("bank.example")}, {QStringLiteral("192.0.2.0/24")}, {}},
        {QStringLiteral("work"), false, {QStringLiteral("work.example")}, {QStringLiteral("198.51.100.0/24")}, {}},
    };

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QString error;
        QVERIFY2(PnvRoutingLists::save(lists, &error), qPrintable(error));
    }

    void fileIsTheUsersOwn()
    {
        QFile file(PnvRoutingLists::path());
        QVERIFY(file.exists());
        QCOMPARE(file.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
        QCOMPARE(PnvRoutingLists::load(), lists);
    }

    void expandBySide()
    {
        const NMStringMap hy2 = PnvRoutingLists::expand(lists, {QStringLiteral("Банки"), QStringLiteral("work")}, true);
        QCOMPARE(hy2.value(QStringLiteral("direct-domains")), QStringLiteral("bank.example"));
        QCOMPARE(hy2.value(QStringLiteral("proxied-subnets")), QStringLiteral("198.51.100.0/24"));
        const NMStringMap awg = PnvRoutingLists::expand(lists, {QStringLiteral("Банки")}, false);
        QVERIFY(!awg.contains(QStringLiteral("direct-domains")));
        QCOMPARE(awg.value(QStringLiteral("direct-subnets")), QStringLiteral("192.0.2.0/24"));
    }

    void savesTheModeAndTheCheckedLists()
    {
        PnvRoutingBlock block(Hy2);
        block.findChild<QComboBox *>(QStringLiteral("routing"))->setCurrentIndex(1);
        check(block, {QStringLiteral("work")});
        const NMStringMap data = written(block);
        QCOMPARE(data.value(QStringLiteral("routing")), QStringLiteral("except-ru"));
        QCOMPARE(data.value(QStringLiteral("routing-lists")), QStringLiteral("work"));
        QCOMPARE(data.value(QStringLiteral("proxied-domains")), QStringLiteral("work.example"));
        QVERIFY(!data.contains(QStringLiteral("direct-subnets")));
        QVERIFY2(block.isValid(), qPrintable(block.problems().join(QLatin1Char('\n'))));
    }

    void knownListsAreWrittenAgainFromTheFile()
    {
        // An entry since removed from the list goes with the next save.
        PnvRoutingBlock block(Hy2);
        block.load({{QStringLiteral("routing"), QStringLiteral("blocked")},
                    {QStringLiteral("routing-lists"), QStringLiteral("Банки")},
                    {QStringLiteral("direct-domains"), QStringLiteral("bank.example, old.example")}});
        QCOMPARE(written(block).value(QStringLiteral("direct-domains")), QStringLiteral("bank.example"));
    }

    void ownEntriesStay()
    {
        PnvRoutingBlock block(Hy2);
        block.load({{QStringLiteral("routing"), QStringLiteral("except-ru")},
                    {QStringLiteral("direct-domains"), QStringLiteral("sub.example")}});
        check(block, {QStringLiteral("Банки")});
        const NMStringMap data = written(block);
        QCOMPARE(data.value(QStringLiteral("direct-domains")), QStringLiteral("bank.example, sub.example"));
        QVERIFY(block.findChild<QLabel *>(QStringLiteral("routingOwnEntries"))->isVisibleTo(&block));
    }

    void anotherUsersListStays()
    {
        PnvRoutingBlock block(Hy2);
        block.load({{QStringLiteral("routing"), QStringLiteral("except-ru")},
                    {QStringLiteral("routing-lists"), QStringLiteral("Банки, чужой")},
                    {QStringLiteral("direct-domains"), QStringLiteral("bank.example, their.example")}});
        const NMStringMap data = written(block);
        QCOMPARE(data.value(QStringLiteral("routing-lists")), QStringLiteral("Банки, чужой"));
        QCOMPARE(data.value(QStringLiteral("direct-domains")), QStringLiteral("bank.example, their.example"));
    }

    void amneziawgTakesDomainsToo()
    {
        PnvRoutingBlock block(Awg);
        block.findChild<QComboBox *>(QStringLiteral("routing"))->setCurrentIndex(2);
        check(block, {QStringLiteral("Банки")});
        const NMStringMap data = written(block);
        QCOMPARE(data.value(QStringLiteral("direct-subnets")), QStringLiteral("192.0.2.0/24"));
        QCOMPARE(data.value(QStringLiteral("direct-domains")), QStringLiteral("bank.example"));
        QVERIFY(block.findChild<QLabel *>(QStringLiteral("routingByResolver")));
    }

    void listState()
    {
        const QString conf = dir.filePath(QStringLiteral("lists.conf")), manifest = dir.filePath(QStringLiteral("m.json"));
        QFile c(conf), m(manifest);
        QVERIFY(c.open(QIODevice::WriteOnly) && m.open(QIODevice::WriteOnly));
        c.write("[blocked]\nsource=runetfreedom/russia-blocked-geosite\nlicense=GPL-3.0\nage-max-days=30\n");
        m.write(R"({"version":1,"lists":{"blocked":{"published":1000000000,"counts":[700001,88576,0],"files":{}}}})");
        c.close();
        m.close();
        const qint64 day = 86400;
        const QString fresh = PnvRoutingBlock::listState(QStringLiteral("blocked"), manifest, conf, 1000000000 + day);
        // The counts in the locale's format: compared by their digits.
        QVERIFY2(QString(fresh).remove(QRegularExpression(QStringLiteral("[^0-9A-Za-z]"))).contains(QLatin1String("700001domains")),
                 qPrintable(fresh));
        QVERIFY2(fresh.contains(QLatin1String("GPL-3.0")), qPrintable(fresh));
        const QString old = PnvRoutingBlock::listState(QStringLiteral("blocked"), manifest, conf, 1000000000 + 31 * day);
        QVERIFY2(old.contains(QLatin1String("30")), qPrintable(old));
        const QString missing = PnvRoutingBlock::listState(QStringLiteral("except-ru"), manifest, conf, 0);
        QVERIFY2(!missing.contains(QLatin1String("700001")), qPrintable(missing));
        QVERIFY(PnvRoutingBlock::listState(QString(), manifest, conf, 0) != missing);
    }

    void dialogChecks()
    {
        QVERIFY(PnvRoutingListsDialog::problems(lists[0], lists).isEmpty());
        PnvRoutingList bad{QStringLiteral("a,b"), true, {QStringLiteral("com"), QStringLiteral("pages.dev")},
                           {QStringLiteral("0.0.0.0/0")}, {}};
        QCOMPARE(PnvRoutingListsDialog::problems(bad, {bad}).size(), 3);
        QCOMPARE(PnvRoutingListsDialog::problems(lists[0], {lists[0], lists[0]}).size(), 1);
        PnvRoutingListsDialog dialog;
        for (const QPlainTextEdit *w : dialog.findChildren<QPlainTextEdit *>())
            QVERIFY2(w->tabChangesFocus(), qPrintable(w->objectName()));
    }

    void exportedListsRoundTrip()
    {
        const QString path = dir.filePath(QStringLiteral("export.json"));
        PnvRoutingListsDialog dialog;
        QVERIFY(dialog.exportFile(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
        QList<PnvRoutingList> read;
        QString error;
        QVERIFY2(PnvRoutingLists::parse(file.readAll(), &read, &error), qPrintable(error));
        QCOMPARE(read, lists);

        QStringList shown;
        dialog.setImportConfirmation([&](const QStringList &changes, bool past) {
            shown = changes;
            return !past;
        });
        QVERIFY(dialog.importFile(path));
        QCOMPARE(shown.first(), QStringLiteral("Your lists already hold everything in the file."));
        QCOMPARE(dialog.findChild<QListWidget *>(QStringLiteral("listNames"))->count(), 2);
    }

    void hostileFilesAreRefused_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("sentence");
        QTest::newRow("deep") << QByteArray(R"({"version":1,"lists":[{"name":"a","purpose":"direct","domains":[[[]]]}]})")
                              << QStringLiteral("not an export");
        QTest::newRow("not-json") << QByteArray("{\"version\":1,") << QStringLiteral("not an export");
        QTest::newRow("newer") << QByteArray(R"({"version":5,"lists":[]})") << QStringLiteral("newer version");
        QTest::newRow("large") << QByteArray(R"({"version":1,"lists":[]})") + QByteArray(PNV_USER_LISTS_MAX_SIZE, ' ')
                               << QStringLiteral("larger than 4 MiB");
        QTest::newRow("suffix") << QByteArray(R"({"version":1,"lists":[{"name":"a","purpose":"direct","domains":["co.uk"]}]})")
                                << QStringLiteral("public suffix");
        QTest::newRow("same-name")
            << QByteArray(R"({"version":1,"lists":[{"name":"a","purpose":"direct"},{"name":"a","purpose":"proxied"}]})")
            << QStringLiteral("list 2 has the name");
    }

    void hostileFilesAreRefused()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, sentence);
        const QString path = dir.filePath(QStringLiteral("hostile.json"));
        QSaveFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.commit());
        PnvRoutingListsDialog dialog;
        bool asked = false;
        dialog.setImportConfirmation([&](const QStringList &, bool) { return asked = true; });
        QVERIFY(!dialog.importFile(path));
        QVERIFY(!asked);
        const QString problems = dialog.findChild<QLabel *>(QStringLiteral("problems"))->text();
        QVERIFY2(problems.contains(sentence), qPrintable(problems));
    }

    void mergeKeepsPurposes()
    {
        const QList<PnvRoutingList> imported{
            {QStringLiteral("Банки"), true, {QStringLiteral("bank.example"), QStringLiteral("pay.example")}, {}, {}},
            {QStringLiteral("work"), true, {}, {QStringLiteral("203.0.113.0/24")}, {}},
            {QStringLiteral("new"), false, {QStringLiteral("new.example")}, {}, {}},
        };
        QList<QPair<QString, QString>> renamed;
        const QList<PnvRoutingList> merged = PnvRoutingLists::merge(lists, imported, false, &renamed);
        QCOMPARE(merged.size(), 4);
        QCOMPARE(merged[0].domains, QStringList({QStringLiteral("bank.example"), QStringLiteral("pay.example")}));
        QCOMPARE(merged[0].subnets, lists[0].subnets);
        QCOMPARE(merged[1], lists[1]);
        QCOMPARE(merged[2].name, QStringLiteral("work (2)"));
        QVERIFY(merged[2].direct);
        QCOMPARE(renamed, (QList<QPair<QString, QString>>{{QStringLiteral("work"), QStringLiteral("work (2)")}}));
        QCOMPARE(PnvRoutingLists::merge(lists, imported, true), imported);

        bool past = true;
        const QStringList replaced = PnvRoutingListsDialog::changes(lists, imported, {}, QString(), &past);
        QVERIFY(replaced.contains(QStringLiteral("work now goes directly; it went through the VPN.")));
        QVERIFY(replaced.contains(QStringLiteral("Банки: 1 domain and 0 addresses and subnets added.")));
        QVERIFY(replaced.contains(QStringLiteral("Банки: 0 domains and 1 address or subnet removed.")));
        QVERIFY(replaced.contains(QStringLiteral("new is new and goes through the VPN: 1 domain and 0 addresses and "
                                                 "subnets.")));
    }

    void applicationsInDirectLists()
    {
        QList<PnvRoutingList> withApps = lists;
        withApps[0].apps = {QStringLiteral("org.kde.dolphin"), QStringLiteral("firefox-esr")};
        withApps[1].apps = {QStringLiteral("org.telegram.desktop")};
        const NMStringMap data = PnvRoutingLists::expand(withApps, {QStringLiteral("Банки"), QStringLiteral("work")}, true);
        QCOMPARE(data.value(QStringLiteral("direct-apps")), QStringLiteral("org.kde.dolphin, firefox-esr"));
        // A list through the VPN forces its applications (11.14); the file is version 3 then.
        QCOMPARE(data.value(QStringLiteral("proxied-apps")), QStringLiteral("org.telegram.desktop"));
        QVERIFY(PnvRoutingLists::toJson(withApps).contains("\"version\": 3"));
        // The file is version 2 once it holds applications, so that 0.3.0 refuses it rather than drop them.
        withApps[1].apps.clear();
        QVERIFY(PnvRoutingLists::toJson(withApps).contains("\"version\": 2"));
        QVERIFY(PnvRoutingLists::toJson(lists).contains("\"version\": 1"));
        QList<PnvRoutingList> read;
        QString error;
        QVERIFY2(PnvRoutingLists::parse(PnvRoutingLists::toJson(withApps), &read, &error), qPrintable(error));
        QCOMPARE(read, withApps);
        const QList<PnvRoutingList> merged = PnvRoutingLists::merge(lists, withApps, false);
        QCOMPARE(merged[0].apps, withApps[0].apps);
        bool past = false;
        QVERIFY(PnvRoutingListsDialog::changes(lists, merged, {}, QString(), &past)
                    .contains(QStringLiteral("Банки: these applications go directly now: org.kde.dolphin, firefox-esr.")));
        // A list that goes through the VPN takes them too, but never one another list sends directly.
        PnvRoutingList proxied = withApps[0];
        proxied.direct = false;
        proxied.name = QStringLiteral("через VPN");
        QVERIFY(PnvRoutingListsDialog::problems(proxied, {proxied}).isEmpty());
        QCOMPARE(PnvRoutingListsDialog::problems(proxied, {withApps[0], proxied}).size(), 2);
        withApps[0].apps << QStringLiteral("-bad");
        QCOMPARE(PnvRoutingListsDialog::problems(withApps[0], withApps).size(), 1);
    }

    void installedApplications()
    {
        PnvApplication app;
        QVERIFY(PnvApplications::parse("[Desktop Entry]\nType=Application\nName=Firefox ESR\nName[ru]=Файрфокс\n"
                                       "Icon=firefox-esr\nCategories=Network;WebBrowser;\n[Desktop Action new]\nName=x\n",
                                       QStringLiteral("firefox-esr"), &app));
        QCOMPARE(app.icon, QStringLiteral("firefox-esr"));
        QVERIFY(app.browser);
        QVERIFY(PnvApplications::parse("[Desktop Entry]\nType=Application\nName=Telegram\nX-Flatpak=org.telegram.desktop\n",
                                       QStringLiteral("org.telegram.desktop"), &app));
        QVERIFY(app.flatpak);
        // A Flatpak application by its app id (12.12); one Flatpak's grammar refuses is not offered.
        QCOMPARE(app.id, QStringLiteral("flatpak:org.telegram.desktop"));
        QVERIFY(!PnvApplications::parse("[Desktop Entry]\nType=Application\nName=X\nX-Flatpak=org.x\n", QStringLiteral("org.x"),
                                        &app));
        QVERIFY(!PnvApplications::parse("[Desktop Entry]\nType=Application\nName=X\nNoDisplay=true\n", QStringLiteral("x"),
                                        &app));
        QVERIFY(!PnvApplications::parse("[Desktop Entry]\nType=Link\nName=X\n", QStringLiteral("x"), &app));
        QVERIFY(!PnvApplications::parse("[Desktop Entry]\nType=Application\nName=X\n", QStringLiteral("-x"), &app));

        QTemporaryDir apps;
        QDir().mkpath(apps.filePath(QStringLiteral("org/kde")));
        QFile f(apps.filePath(QStringLiteral("org/kde/dolphin.desktop")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Desktop Entry]\nType=Application\nName=Dolphin\nIcon=system-file-manager\n");
        f.close();
        // Two desktop files of one Flatpak application: one entry.
        for (const char *name : {"im.riot.Riot.desktop", "im.riot.Riot.UrlHandler.desktop"}) {
            QFile e(apps.filePath(QString::fromLatin1(name)));
            QVERIFY(e.open(QIODevice::WriteOnly));
            e.write("[Desktop Entry]\nType=Application\nName=Element\nX-Flatpak=im.riot.Riot\n");
        }
        const QList<PnvApplication> found = PnvApplications::installed({apps.path()});
        QCOMPARE(found.size(), 2);
        QCOMPARE(found[0].id, QStringLiteral("org-kde-dolphin"));
        QCOMPARE(found[1].id, QStringLiteral("flatpak:im.riot.Riot"));
    }

    void thePickerKeepsWhatIsNotInstalled()
    {
        QList<PnvRoutingList> withApps = lists;
        withApps[0].apps = {QStringLiteral("gone.app"), QStringLiteral("firefox-esr")};
        QString error;
        QVERIFY2(PnvRoutingLists::save(withApps, &error), qPrintable(error));
        PnvRoutingListsDialog dialog;
        dialog.setInstalled({{QStringLiteral("firefox-esr"), QStringLiteral("Firefox ESR"), QString(), true},
                             {QStringLiteral("org.kde.dolphin"), QStringLiteral("Dolphin"), QString(), false},
                             {QStringLiteral("org.telegram.desktop"), QStringLiteral("Telegram"), QString(), false}});
        auto *apps = dialog.findChild<QListWidget *>(QStringLiteral("listApps"));
        QCOMPARE(apps->count(), 4);
        // Telegram cannot be followed (12.11): said, and not offered.
        QCOMPARE(apps->item(2)->text(), QStringLiteral("Telegram (cannot be followed)"));
        QVERIFY(!(apps->item(2)->flags() & Qt::ItemIsEnabled));
        QCOMPARE(apps->item(3)->text(), QStringLiteral("gone.app (not installed)"));
        QCOMPARE(apps->item(3)->checkState(), Qt::Checked);
        // Its networks instead (12.13b): added, then nothing more to add.
        auto *telegram = dialog.findChild<QPushButton *>(QStringLiteral("addTelegram"));
        auto *subnets = dialog.findChild<QPlainTextEdit *>(QStringLiteral("listSubnets"));
        dialog.setTelegramNetworks({}, {});
        QVERIFY(!telegram->isEnabled());
        dialog.setTelegramNetworks({QStringLiteral("149.154.160.0/20"), QStringLiteral("2001:b28:f23d::/48")},
                                   QDateTime(QDate(2026, 12, 10), QTime(0, 0)));
        QVERIFY(telegram->isEnabled());
        telegram->click();
        QVERIFY(subnets->toPlainText().endsWith(QLatin1String("149.154.160.0/20\n2001:b28:f23d::/48")));
        QVERIFY(!telegram->isEnabled());
        subnets->setPlainText(subnets->toPlainText().remove(QLatin1String("\n2001:b28:f23d::/48")));
        QVERIFY(telegram->isEnabled() && telegram->text().startsWith(QLatin1String("Update")));
        telegram->click();
        QVERIFY(!telegram->isEnabled());
        QVERIFY(dialog.findChild<QLabel *>(QStringLiteral("appWarning"))->text().contains(QLatin1String("Firefox ESR")));
        apps->item(1)->setCheckState(Qt::Checked);
        dialog.findChild<QLineEdit *>(QStringLiteral("listAppSearch"))->setText(QStringLiteral("dolph"));
        QVERIFY(apps->item(0)->isHidden() && !apps->item(1)->isHidden());
        dialog.setUpdateConfirmation([](const QStringList &) { return false; });
        dialog.accept();
        QCOMPARE(PnvRoutingLists::load()[0].apps,
                 QStringList({QStringLiteral("gone.app"), QStringLiteral("firefox-esr"), QStringLiteral("org.kde.dolphin")}));
        QVERIFY2(PnvRoutingLists::save(lists, &error), qPrintable(error));
    }

    void coveragePastTheBoundsNeedsAConfirmation()
    {
        const QString conf = dir.filePath(QStringLiteral("caps.conf"));
        QFile c(conf);
        QVERIFY(c.open(QIODevice::WriteOnly));
        c.write("[ru]\ncover4-max=0.025\nprefix4-min=10\nprefix6-min=19\n");
        c.close();
        auto with = [this](const QString &subnet) {
            QList<PnvRoutingList> out = lists;
            out[0].subnets.append(subnet);
            return out;
        };
        bool past = true;
        QStringList shown = PnvRoutingListsDialog::changes(lists, with(QStringLiteral("203.0.113.0/24")), {}, conf, &past);
        QVERIFY(!past);
        QVERIFY2(shown.contains(QStringLiteral("The broadest direct IPv4 prefix is /24; the Russian list's is /10 at "
                                               "most.")),
                 qPrintable(shown.join(QLatin1Char('\n'))));
        shown = PnvRoutingListsDialog::changes(lists, with(QStringLiteral("10.0.0.0/8")), {}, conf, &past);
        QVERIFY(past);
        QVERIFY(shown.last().startsWith(QStringLiteral("That is more than")));
        PnvRoutingListsDialog::changes(lists, with(QStringLiteral("2000::/16")), {}, conf, &past);
        QVERIFY(past);
        // What the lists already send past the VPN is not asked about again.
        PnvRoutingListsDialog::changes(with(QStringLiteral("10.0.0.0/8")), with(QStringLiteral("10.0.0.0/8")), {}, conf,
                                       &past);
        QVERIFY(!past);
        // Without the bounds, any further reach is asked about.
        PnvRoutingListsDialog::changes(lists, with(QStringLiteral("203.0.113.0/24")), {}, QString(), &past);
        QVERIFY(past);

        const QString path = dir.filePath(QStringLiteral("wide.json"));
        QSaveFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly)
                && file.write(R"({"version":1,"lists":[{"name":"all","purpose":"direct","subnets":["0.0.0.0/1"]}]})") > 0
                && file.commit());
        PnvRoutingListsDialog dialog;
        dialog.setImportConfirmation([](const QStringList &, bool past) { return !past; });
        QVERIFY(!dialog.importFile(path));
        QCOMPARE(dialog.findChild<QListWidget *>(QStringLiteral("listNames"))->count(), 2);
        dialog.setImportConfirmation([](const QStringList &, bool) { return true; });
        QVERIFY(dialog.importFile(path));
        QCOMPARE(dialog.findChild<QListWidget *>(QStringLiteral("listNames"))->count(), 3);
    }
};

QTEST_MAIN(TestRoutingBlock)
#include "test_routing_block.moc"
