// SPDX-License-Identifier: MIT
// The editor plugins as plasma-nm loads them (8.21, in place of the desktop checks of the “Add VPN” list and the
// Russian forms): the metadata and its Russian name, the factory, the form and the secret prompt. With the Russian
// catalog, every text of ours is translated or a technical term, and so is every problem message.
// Usage: test-editor-plugins <module>... (the built plugin files)
#include <KLocalizedString>
#include <KMessageWidget>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <QAbstractButton>
#include <QApplication>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTest>

#include "explain.h"
#include "messages.h"
#include "pnv-banners.h"
#include "pnv-profile.h"
#include "vpnuiplugin.h"

static QStringList Modules;

// Kept as they are in Russian: protocol, format and field names, units, sample values.
static const QStringList Terms = {
    QStringLiteral("Hysteria2"), QStringLiteral("TUIC"),     QStringLiteral("AnyTLS"),      QStringLiteral("ShadowTLS"),
    QStringLiteral("Shadowsocks"), QStringLiteral("VLESS"),  QStringLiteral("VMess"),  QStringLiteral("XHTTP"),       QStringLiteral("Reality"),
    QStringLiteral("AmneziaWG"), QStringLiteral("AmneziaVPN"), QStringLiteral("WireGuard"), QStringLiteral("Salamander"),
    QStringLiteral("TLS"),       QStringLiteral("SNI"),      QStringLiteral("ALPN"),        QStringLiteral("MTU"),
    QStringLiteral("UUID"),      QStringLiteral("DNS"),      QStringLiteral("IPv4"),        QStringLiteral("IPv6"),
    QStringLiteral("UDP"),       QStringLiteral("TCP"),      QStringLiteral("QUIC"),        QStringLiteral("JSON"),
    QStringLiteral("VPN"),       QStringLiteral("RTT"),      QStringLiteral("h3"),          QStringLiteral("http"),
    QStringLiteral("sing-box"),  QStringLiteral("xray"),     QStringLiteral("plasma-nm-vpn"), QStringLiteral("none"),
    QStringLiteral("Mbps"),      QStringLiteral("kill"),     QStringLiteral("switch"),      QStringLiteral("www"),
    QStringLiteral("example"),   QStringLiteral("com"),      QStringLiteral("fd00"),        QStringLiteral("Jc"),
    // Kept in English in the catalog on purpose: the protocols' own terms.
    QStringLiteral("Heartbeat"), QStringLiteral("Keepalive"), QStringLiteral("Short"),      QStringLiteral("ID"),
    QStringLiteral("Base64"),    QStringLiteral("Trojan"),    QStringLiteral("WebSocket"),  QStringLiteral("gRPC"),
};

// The texts in root that carry English words other than the terms.
static QStringList untranslated(const QWidget *root)
{
    static const QRegularExpression cyrillic(QStringLiteral("[А-Яа-яЁё]")), tags(QStringLiteral("<[^>]*>")),
        word(QStringLiteral("[A-Za-z][A-Za-z0-9]*"));
    QStringList texts, bad;

    for (const QLabel *w : root->findChildren<QLabel *>())
        texts << w->text();
    for (const QGroupBox *w : root->findChildren<QGroupBox *>())
        texts << w->title();
    for (const QAbstractButton *w : root->findChildren<QAbstractButton *>())
        texts << w->text();
    for (const QLineEdit *w : root->findChildren<QLineEdit *>())
        texts << w->placeholderText();
    for (const QPlainTextEdit *w : root->findChildren<QPlainTextEdit *>())
        texts << w->placeholderText();
    for (const KMessageWidget *w : root->findChildren<KMessageWidget *>())
        texts << w->text();
    for (const QWidget *w : root->findChildren<QWidget *>())
        texts << w->toolTip();
    for (QString t : std::as_const(texts)) {
        t.remove(tags);
        if (t.isEmpty() || t.contains(cyrillic))
            continue;
        for (auto it = word.globalMatch(t); it.hasNext();)
            if (!Terms.contains(it.next().captured())) {
                bad << t;
                break;
            }
    }
    bad.removeDuplicates();
    return bad;
}

static std::unique_ptr<VpnUiPlugin> load(const KPluginMetaData &md)
{
    auto result = KPluginFactory::instantiatePlugin<VpnUiPlugin>(md);
    return std::unique_ptr<VpnUiPlugin>(result.plugin);
}

class TestEditorPlugins : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void allAreThere()
    {
        QStringList services;
        for (const QString &module : std::as_const(Modules))
            services << KPluginMetaData(module).value(QStringLiteral("X-NetworkManager-Services"));
        services.sort();
        QCOMPARE(services, QStringList({QStringLiteral(PNV_SERVICE_AMNEZIAWG), QStringLiteral(PNV_SERVICE_ANYTLS),
                                        QStringLiteral(PNV_SERVICE_HYSTERIA2), QStringLiteral(PNV_SERVICE_SHADOWSOCKS),
                                        QStringLiteral(PNV_SERVICE_SHADOWTLS),
                                        QStringLiteral(PNV_SERVICE_TROJAN), QStringLiteral(PNV_SERVICE_TUIC),
                                        QStringLiteral(PNV_SERVICE_VLESS), QStringLiteral(PNV_SERVICE_VMESS)}));
    }

    void plugins_data()
    {
        QTest::addColumn<QString>("module");
        for (const QString &module : std::as_const(Modules))
            QTest::newRow(qPrintable(QFileInfo(module).baseName())) << module;
    }

    // What the “+” list shows, and what plasma-nm does with the entry.
    void plugins()
    {
        QFETCH(QString, module);
        const KPluginMetaData md(module);
        QVERIFY(md.isValid());
        QCOMPARE(md.category(), QStringLiteral("VPNService"));
        QVERIFY2(md.description().startsWith(QStringLiteral("VPN-соединение ")), qPrintable(md.description()));
        QVERIFY(md.description().endsWith(QStringLiteral(" (plasma-nm-vpn)")));
        const auto plugin = load(md);
        QVERIFY(plugin);
        QVERIFY(plugin->supportedFileExtensions().isEmpty());

        NetworkManager::VpnSetting::Ptr setting(new NetworkManager::VpnSetting);
        setting->setServiceType(md.value(QStringLiteral("X-NetworkManager-Services")));
        std::unique_ptr<SettingWidget> form(plugin->widget(setting, nullptr));
        QVERIFY(form);
        const QStringList formTexts = untranslated(form.get());
        QVERIFY2(formTexts.isEmpty(), qPrintable(formTexts.join(QStringLiteral(" | "))));
        // Tab leaves a multi-line field: the keyboard reaches what follows it.
        for (const QPlainTextEdit *w : form->findChildren<QPlainTextEdit *>())
            QVERIFY2(w->tabChangesFocus(), qPrintable(w->objectName()));
        // A newer release's profile: the form says so and cannot be saved, as it would drop what it does not know (11.1).
        NetworkManager::VpnSetting::Ptr newer(new NetworkManager::VpnSetting);
        newer->setServiceType(setting->serviceType());
        newer->setData({{QStringLiteral("schema"), QString::number(PNV_SCHEMA_VERSION + 1)}});
        std::unique_ptr<SettingWidget> locked(plugin->widget(newer, nullptr));
        const auto *tooNew = locked->findChild<KMessageWidget *>(QStringLiteral("tooNew"));
        QVERIFY(tooNew && !tooNew->isHidden() && !locked->isValid());
        QVERIFY2(untranslated(locked.get()).isEmpty(), qPrintable(untranslated(locked.get()).join(QStringLiteral(" | "))));
        QVERIFY(form->findChild<KMessageWidget *>(QStringLiteral("tooNew"))->isHidden());
        std::unique_ptr<SettingWidget> prompt(plugin->askUser(setting, {}, nullptr));
        QVERIFY(prompt);
        const QStringList promptTexts = untranslated(prompt.get());
        QVERIFY2(promptTexts.isEmpty(), qPrintable(promptTexts.join(QStringLiteral(" | "))));
    }

    void messages()
    {
        static const QRegularExpression cyrillic(QStringLiteral("[А-Яа-яЁё]"));
        for (int c = PNV_CODES_VALIDATOR_FIRST; c <= PNV_CODES_LAST; c++) {
            const PnvProblem p{PnvCode(c), const_cast<char *>("key"), const_cast<char *>("detail"), 0, 0, 1};
            if (pnvHasMessage(PnvCode(c)))
                QVERIFY2(pnvProblemMessage(p).contains(cyrillic), pnv_code_name(PnvCode(c)));
        }
    }

    // The banner's lines naming applications, as the notifier shows them (12.13): translated, the ids kept.
    void banners()
    {
        QCOMPARE(pnvBannerText(QStringLiteral(PNV_BANNER_UNFOLLOWED "org.telegram.desktop")),
                 QStringLiteral("Не отслеживаются и потому идут по режиму маршрутизации: org.telegram.desktop"));
        QVERIFY(pnvBannerText(QStringLiteral(PNV_BANNER_NEWLY_DIRECT "opera")).startsWith(QStringLiteral("Отслеживаются")));
        QVERIFY(pnvBannerText(QStringLiteral(PNV_BANNER_STATUS "opera: followed (3)")).contains(QStringLiteral("юнит")));
    }
};

int main(int argc, char **argv)
{
    // gettext ignores LANGUAGE in the C locales (C.UTF-8 included): ru_RU.UTF-8 as built for the test.
    qputenv("LOCPATH", PNV_LOCPATH);
    qputenv("LC_ALL", "ru_RU.UTF-8");
    qputenv("LANGUAGE", "ru");
    QLocale::setDefault(QLocale(QStringLiteral("ru_RU")));
    QApplication app(argc, argv);
    KLocalizedString::setLanguages({QStringLiteral("ru")});
    KLocalizedString::addDomainLocaleDir("plasma-nm-vpn", QStringLiteral(PNV_LOCALE_DIR));
    QStringList args = app.arguments();
    Modules = args.mid(1);
    TestEditorPlugins test;
    return QTest::qExec(&test, QStringList{args.first()});
}

#include "test_editor_plugins.moc"
