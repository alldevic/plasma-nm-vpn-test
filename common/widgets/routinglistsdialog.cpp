// SPDX-License-Identifier: MIT
#include "routinglistsdialog.h"

#include <KLocalizedString>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "messages.h"
#include "pnv-profile.h"

static QStringList lines(const QPlainTextEdit *edit)
{
    QStringList out;
    for (const QString &line : edit->toPlainText().split(QLatin1Char('\n')))
        if (!line.trimmed().isEmpty())
            out.append(line.trimmed());
    return out;
}

PnvRoutingListsDialog::PnvRoutingListsDialog(QWidget *parent)
    : QDialog(parent)
    , m_names(new QListWidget(this))
    , m_name(new QLineEdit(this))
    , m_purpose(new QComboBox(this))
    , m_domains(new QPlainTextEdit(this))
    , m_subnets(new QPlainTextEdit(this))
    , m_appSearch(new QLineEdit(this))
    , m_apps(new QListWidget(this))
    , m_appWarning(new QLabel(this))
    , m_telegram(new QPushButton(this))
    , m_telegramNote(new QLabel(this))
    , m_installed(PnvApplications::installed())
    , m_problems(new QLabel(this))
    , m_buttons(new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this))
{
    setWindowTitle(i18nc("@title:window", "Your Routing Lists"));
    m_names->setObjectName(QStringLiteral("listNames"));
    m_names->setAccessibleName(i18nc("@info accessible name", "Your lists"));
    m_name->setObjectName(QStringLiteral("listName"));
    m_purpose->setObjectName(QStringLiteral("listPurpose"));
    m_purpose->addItem(i18nc("@item:inlistbox list purpose", "Directly"), QStringLiteral("direct"));
    m_purpose->addItem(i18nc("@item:inlistbox list purpose", "Through the VPN"), QStringLiteral("proxied"));
    m_domains->setObjectName(QStringLiteral("listDomains"));
    m_domains->setPlaceholderText(i18nc("@info:placeholder", "One domain a line, e.g. bank.example; its subdomains "
                                                             "are included"));
    m_subnets->setObjectName(QStringLiteral("listSubnets"));
    m_domains->setTabChangesFocus(true);
    m_subnets->setTabChangesFocus(true);
    m_subnets->setPlaceholderText(i18nc("@info:placeholder", "One address or subnet a line, e.g. 192.0.2.0/24"));
    m_appSearch->setObjectName(QStringLiteral("listAppSearch"));
    m_appSearch->setPlaceholderText(i18nc("@info:placeholder", "Type to search the applications"));
    m_appSearch->setClearButtonEnabled(true);
    m_appSearch->setAccessibleName(i18nc("@info accessible name", "Search the applications"));
    m_apps->setObjectName(QStringLiteral("listApps"));
    m_apps->setAccessibleName(i18nc("@info accessible name", "Applications of the list"));
    m_appWarning->setObjectName(QStringLiteral("appWarning"));
    m_appWarning->setWordWrap(true);
    m_appWarning->setTextFormat(Qt::PlainText);
    m_problems->setObjectName(QStringLiteral("problems"));
    m_problems->setWordWrap(true);
    m_problems->setTextFormat(Qt::PlainText);

    auto *add = new QPushButton(i18nc("@action:button", "Add"), this);
    auto *remove = new QPushButton(i18nc("@action:button", "Remove"), this);
    add->setObjectName(QStringLiteral("addList"));
    remove->setObjectName(QStringLiteral("removeList"));
    auto *left = new QVBoxLayout;
    left->addWidget(m_names);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(remove);
    left->addLayout(buttons);

    auto *form = new QFormLayout;
    auto row = [form](const QString &text, QWidget *field) {
        auto *label = new QLabel(text);
        label->setBuddy(field);
        form->addRow(label, field);
    };
    row(i18nc("@label:textbox", "Name:"), m_name);
    row(i18nc("@label:listbox", "Goes:"), m_purpose);
    row(i18nc("@label:textbox", "Domains:"), m_domains);
    row(i18nc("@label:textbox", "Addresses and subnets:"), m_subnets);
    auto *apps = new QVBoxLayout;
    apps->addWidget(m_appSearch);
    apps->addWidget(m_apps);
    auto *appsLabel = new QLabel(i18nc("@label:listbox", "Applications:"));
    appsLabel->setBuddy(m_apps);
    form->addRow(appsLabel, apps);
    auto *appsNote = new QLabel(i18nc("@info", "Only on a connection for you alone, and only for applications Plasma "
                                               "started. In a list that goes directly, an application goes past the "
                                               "VPN before any list or mode, its DNS queries still through it. In a "
                                               "list that goes through the VPN, an application goes only through it "
                                               "while the connection routes by a mode, and nowhere else while it "
                                               "connects or after it fails with the kill switch; your own disconnect, "
                                               "or a failure without the kill switch, lets it go directly. A Flatpak "
                                               "application is followed by its sandbox, which it can leave if it may "
                                               "start programs outside it."),
                                this);
    appsNote->setWordWrap(true);
    form->addRow(appsNote);
    form->addRow(m_appWarning);
    // Telegram cannot be followed as Plasma starts it: its networks instead, copied into the list (12.13b).
    m_telegram->setObjectName(QStringLiteral("addTelegram"));
    m_telegramNote->setObjectName(QStringLiteral("telegramNote"));
    m_telegramNote->setWordWrap(true);
    form->addRow(m_telegram);
    form->addRow(m_telegramNote);
    connect(m_telegram, &QPushButton::clicked, this, [this] {
        QStringList subnets = lines(m_subnets);
        for (const QString &n : std::as_const(m_telegramNetworks))
            if (!subnets.contains(n))
                subnets << n;
        m_subnets->setPlainText(subnets.join(QLatin1Char('\n')));
    });
    {
        QFile cidr(QStringLiteral("/var/cache/plasma-nm-vpn/lists/telegram.cidr"));
        QStringList networks;
        if (cidr.size() < 65536 && cidr.open(QIODevice::ReadOnly) && cidr.readLine() == "pnv-cidr 1\n")
            while (!cidr.atEnd())
                networks << QString::fromLatin1(cidr.readLine()).trimmed();
        networks.removeAll(QString());
        m_telegramNetworks = networks;
        m_telegramFetched = QFileInfo(cidr).lastModified();
    }
    auto *note = new QLabel(i18nc("@info", "AmneziaWG connections match a list's domains in what applications ask the "
                                           "system's DNS."),
                            this);
    note->setWordWrap(true);
    form->addRow(note);
    form->addRow(m_problems);

    auto *columns = new QHBoxLayout;
    columns->addLayout(left, 1);
    columns->addLayout(form, 2);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(columns);
    layout->addWidget(m_buttons);
    QWidget::setTabOrder({m_names, add, remove, m_name});

    auto *importButton = m_buttons->addButton(i18nc("@action:button", "Import…"), QDialogButtonBox::ActionRole);
    auto *exportButton = m_buttons->addButton(i18nc("@action:button", "Export…"), QDialogButtonBox::ActionRole);
    importButton->setObjectName(QStringLiteral("importLists"));
    exportButton->setObjectName(QStringLiteral("exportLists"));
    connect(importButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, i18nc("@title:window", "Import Routing Lists"), {},
                                                          i18nc("@item:inlistbox file type", "Routing lists (*.json)"));
        if (!path.isEmpty())
            importFile(path);
    });
    connect(exportButton, &QPushButton::clicked, this, [this] {
        const QString path =
            QFileDialog::getSaveFileName(this, i18nc("@title:window", "Export Routing Lists"),
                                         QStringLiteral("routing-lists.json"),
                                         i18nc("@item:inlistbox file type", "Routing lists (*.json)"));
        if (!path.isEmpty())
            exportFile(path);
    });

    connect(m_buttons, &QDialogButtonBox::accepted, this, &PnvRoutingListsDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &PnvRoutingListsDialog::reject);
    connect(add, &QPushButton::clicked, this, [this] {
        store();
        PnvRoutingList list;
        list.name = i18nc("@item default name of a new list", "New list");
        for (int n = 2; std::any_of(m_lists.cbegin(), m_lists.cend(), [&](const PnvRoutingList &l) {
                 return l.name == list.name;
             });
             n++)
            list.name = i18nc("@item default name of a new list", "New list %1", n);
        m_lists.append(list);
        m_names->addItem(list.name);
        m_names->setCurrentRow(m_lists.size() - 1);
        m_name->selectAll();
        m_name->setFocus();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = m_names->currentRow();
        if (row < 0)
            return;
        m_current = -1;
        m_lists.removeAt(row);
        delete m_names->takeItem(row);
        select(m_names->currentRow());
        refresh();
    });
    connect(m_names, &QListWidget::currentRowChanged, this, [this](int row) {
        store();
        select(row);
    });
    connect(m_name, &QLineEdit::textChanged, this, [this] {
        store();
        if (m_current >= 0)
            m_names->item(m_current)->setText(m_name->text());
    });
    connect(m_purpose, &QComboBox::currentIndexChanged, this, &PnvRoutingListsDialog::store);
    connect(m_domains, &QPlainTextEdit::textChanged, this, &PnvRoutingListsDialog::store);
    connect(m_subnets, &QPlainTextEdit::textChanged, this, &PnvRoutingListsDialog::store);
    connect(m_apps, &QListWidget::itemChanged, this, &PnvRoutingListsDialog::store);
    connect(m_appSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        for (int i = 0; i < m_apps->count(); i++) {
            QListWidgetItem *item = m_apps->item(i);
            item->setHidden(!item->text().contains(text, Qt::CaseInsensitive)
                            && !item->data(Qt::UserRole).toString().contains(text, Qt::CaseInsensitive));
        }
    });

    QString error;
    m_saved = PnvRoutingLists::load(&error);
    setLists(m_saved);
    if (!error.isEmpty()) {
        // Never overwrite a file that did not parse: the user may have more in it than this dialog read.
        m_unreadable = true;
        m_problems->setText(i18nc("@info", "Your lists file cannot be read (%1); nothing is saved.", error));
        for (QPushButton *b : {m_buttons->button(QDialogButtonBox::Save), importButton, exportButton})
            b->setEnabled(false);
    }
}

void PnvRoutingListsDialog::setLists(const QList<PnvRoutingList> &lists)
{
    m_current = -1;
    m_lists = lists;
    m_names->clear();
    for (const PnvRoutingList &l : std::as_const(m_lists))
        m_names->addItem(l.name);
    m_names->setCurrentRow(m_lists.isEmpty() ? -1 : 0);
    select(m_names->currentRow());
}

PnvRoutingListsDialog::~PnvRoutingListsDialog() = default;

void PnvRoutingListsDialog::setUpdateConfirmation(std::function<bool(const QStringList &)> confirm)
{
    m_confirm = std::move(confirm);
}

void PnvRoutingListsDialog::setImportConfirmation(std::function<bool(const QStringList &, bool)> confirm)
{
    m_confirmImport = std::move(confirm);
}

static QString entries(qsizetype domains, qsizetype subnets)
{
    return i18nc("@info a list's entries: '3 domains and 1 address or subnet'", "%1 and %2",
                 i18ncp("@info", "%1 domain", "%1 domains", domains),
                 i18ncp("@info", "%1 address or subnet", "%1 addresses and subnets", subnets));
}

static qsizetype missing(const QStringList &from, const QStringList &in)
{
    return std::count_if(from.cbegin(), from.cend(), [&](const QString &s) { return !in.contains(s); });
}

struct Reach {
    double cover4;
    guint prefix4, prefix6;
};

static Reach reach(const QList<PnvRoutingList> &lists)
{
    QList<QByteArray> subnets;
    for (const PnvRoutingList &l : lists)
        if (l.direct)
            for (const QString &s : l.subnets)
                subnets.append(s.toUtf8());
    QList<const char *> items;
    for (const QByteArray &s : std::as_const(subnets))
        items.append(s.constData());
    items.append(nullptr);
    Reach r;
    pnv_user_lists_reach(items.constData(), &r.cover4, &r.prefix4, &r.prefix6);
    return r;
}

QStringList PnvRoutingListsDialog::changes(const QList<PnvRoutingList> &before, const QList<PnvRoutingList> &after,
                                           const QList<QPair<QString, QString>> &renamed, const QString &caps,
                                           bool *past)
{
    QStringList out;
    for (const auto &[from, to] : renamed)
        out << i18nc("@info", "The file's %1 goes the other way than yours, so it is added as %2.", from, to);
    for (const PnvRoutingList &l : after) {
        auto old = std::find_if(before.cbegin(), before.cend(), [&](const PnvRoutingList &b) { return b.name == l.name; });
        if (old == before.cend()) {
            out << (l.direct ? i18nc("@info", "%1 is new and goes directly: %2.", l.name,
                                     entries(l.domains.size(), l.subnets.size()))
                             : i18nc("@info", "%1 is new and goes through the VPN: %2.", l.name,
                                     entries(l.domains.size(), l.subnets.size())));
            if (!l.apps.isEmpty())
                out << (l.direct ? i18nc("@info", "%1: these applications go directly now: %2.", l.name,
                                         l.apps.join(QStringLiteral(", ")))
                                 : i18nc("@info", "%1: these applications go only through the VPN now: %2.", l.name,
                                         l.apps.join(QStringLiteral(", "))));
            continue;
        }
        if (old->direct != l.direct)
            out << (l.direct ? i18nc("@info", "%1 now goes directly; it went through the VPN.", l.name)
                             : i18nc("@info", "%1 now goes through the VPN; it went directly.", l.name));
        const qsizetype domains = missing(l.domains, old->domains), subnets = missing(l.subnets, old->subnets);
        if (domains || subnets)
            out << i18nc("@info", "%1: %2 added.", l.name, entries(domains, subnets));
        const qsizetype gone = missing(old->domains, l.domains), gone6 = missing(old->subnets, l.subnets);
        if (gone || gone6)
            out << i18nc("@info", "%1: %2 removed.", l.name, entries(gone, gone6));
        QStringList appsIn, appsOut;
        for (const QString &a : l.apps)
            if (!old->apps.contains(a))
                appsIn << a;
        for (const QString &a : old->apps)
            if (!l.apps.contains(a))
                appsOut << a;
        // A list whose direction flips takes its applications with it (11.14).
        if (old->direct != l.direct)
            appsIn = l.apps;
        if (!appsIn.isEmpty())
            out << (l.direct ? i18nc("@info", "%1: these applications go directly now: %2.", l.name,
                                     appsIn.join(QStringLiteral(", ")))
                             : i18nc("@info", "%1: these applications go only through the VPN now: %2.", l.name,
                                     appsIn.join(QStringLiteral(", "))));
        if (!appsOut.isEmpty())
            out << (l.direct ? i18nc("@info", "%1: these applications no longer go directly: %2.", l.name,
                                     appsOut.join(QStringLiteral(", ")))
                             : i18nc("@info", "%1: these applications no longer go only through the VPN: %2.", l.name,
                                     appsOut.join(QStringLiteral(", "))));
    }
    for (const PnvRoutingList &b : before)
        if (std::none_of(after.cbegin(), after.cend(), [&](const PnvRoutingList &l) { return l.name == b.name; }))
            out << i18nc("@info", "%1 is removed.", b.name);
    if (out.isEmpty())
        out << i18nc("@info", "Your lists already hold everything in the file.");

    // The downloaded direct list's bounds (lists.conf), what its source may send past the VPN (9.11).
    QSettings conf(caps, QSettings::IniFormat);
    conf.beginGroup(QStringLiteral("ru"));
    bool ok4, okp4, okp6;
    const double cover4Max = conf.value(QStringLiteral("cover4-max")).toString().toDouble(&ok4);
    const uint prefix4Min = conf.value(QStringLiteral("prefix4-min")).toString().toUInt(&okp4);
    const uint prefix6Min = conf.value(QStringLiteral("prefix6-min")).toString().toUInt(&okp6);
    const bool bounded = ok4 && okp4 && okp6;
    const Reach was = reach(before), will = reach(after);
    const QLocale locale;
    if (will.prefix4 <= 32) {
        const QString addresses = locale.toString(qRound64(will.cover4 * 4294967296.0));
        const QString percent = locale.toString(will.cover4 * 100, 'f', 3);
        out << (bounded ? i18nc("@info", "Your direct lists then send %1 IPv4 addresses past the VPN, %2 % of the "
                                         "space; the downloaded Russian list may send %3 %.",
                                addresses, percent, locale.toString(cover4Max * 100, 'f', 3))
                        : i18nc("@info", "Your direct lists then send %1 IPv4 addresses past the VPN, %2 % of the "
                                         "space.",
                                addresses, percent));
        out << (bounded ? i18nc("@info", "The broadest direct IPv4 prefix is /%1; the Russian list's is /%2 at most.",
                                will.prefix4, prefix4Min)
                        : i18nc("@info", "The broadest direct IPv4 prefix is /%1.", will.prefix4));
    }
    if (will.prefix6 <= 128)
        out << (bounded ? i18nc("@info", "The broadest direct IPv6 prefix is /%1; the Russian list's is /%2 at most.",
                                will.prefix6, prefix6Min)
                        : i18nc("@info", "The broadest direct IPv6 prefix is /%1.", will.prefix6));
    const bool further = will.cover4 > was.cover4 || will.prefix4 < was.prefix4 || will.prefix6 < was.prefix6;
    *past = further
        && (!bounded || will.cover4 > cover4Max || will.prefix4 < prefix4Min || will.prefix6 < prefix6Min);
    if (*past)
        out << i18nc("@info", "That is more than the downloaded Russian list may send past the VPN. Import it only if you "
                              "trust where the file came from: it takes these addresses out of the tunnel.");
    return out;
}

bool PnvRoutingListsDialog::preview(const QList<PnvRoutingList> &imported, bool *replace)
{
    QDialog dialog(this);
    dialog.setWindowTitle(i18nc("@title:window", "Import Routing Lists"));
    auto *text = new QLabel(&dialog);
    text->setObjectName(QStringLiteral("importChanges"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    auto *replacing = new QCheckBox(i18nc("@option:check", "Replace your lists with the file's; yours that it lacks "
                                                           "are removed"),
                                    &dialog);
    auto *confirm = new QCheckBox(i18nc("@option:check", "Send these addresses past the VPN"), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(i18nc("@action:button", "Import"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(text);
    layout->addWidget(replacing);
    layout->addWidget(confirm);
    layout->addWidget(buttons);

    auto update = [&] {
        QList<QPair<QString, QString>> renamed;
        const QList<PnvRoutingList> after = PnvRoutingLists::merge(m_lists, imported, replacing->isChecked(), &renamed);
        bool past = false;
        const QStringList lines = changes(m_lists, after, renamed, QStringLiteral(PNV_SHARE_DIR "/lists.conf"), &past);
        text->setText(QStringLiteral("• ") + lines.join(QStringLiteral("\n• ")));
        confirm->setVisible(past);
        if (!past)
            confirm->setChecked(false);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!past || confirm->isChecked());
    };
    connect(replacing, &QCheckBox::toggled, &dialog, update);
    connect(confirm, &QCheckBox::toggled, &dialog, update);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    update();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *replace = replacing->isChecked();
    return true;
}

bool PnvRoutingListsDialog::importFile(const QString &path, bool replace)
{
    QFile file(path);
    QList<PnvRoutingList> imported;
    QString error;

    store();
    if (!file.open(QIODevice::ReadOnly)) {
        m_problems->setText(i18nc("@info", "%1 cannot be read: %2", path, file.errorString()));
        return false;
    }
    if (!PnvRoutingLists::parse(file.read(PNV_USER_LISTS_MAX_SIZE + 1), &imported, &error)) {
        m_problems->setText(i18nc("@info", "%1 is not imported. %2", path, error));
        return false;
    }
    if (m_confirmImport) {
        QList<QPair<QString, QString>> renamed;
        bool past = false;
        const QStringList lines = changes(m_lists, PnvRoutingLists::merge(m_lists, imported, replace, &renamed), renamed,
                                          QStringLiteral(PNV_SHARE_DIR "/lists.conf"), &past);
        if (!m_confirmImport(lines, past))
            return false;
    } else if (!preview(imported, &replace)) {
        return false;
    }
    setLists(PnvRoutingLists::merge(m_lists, imported, replace));
    return true;
}

bool PnvRoutingListsDialog::exportFile(const QString &path)
{
    QSaveFile file(path);

    store();
    for (const PnvRoutingList &l : std::as_const(m_lists))
        if (!problems(l, m_lists).isEmpty())
            return false;
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(PnvRoutingLists::toJson(m_lists)) < 0 || !file.commit()) {
        m_problems->setText(i18nc("@info", "Your lists could not be exported: %1", file.errorString()));
        return false;
    }
    return true;
}

void PnvRoutingListsDialog::setInstalled(const QList<PnvApplication> &apps)
{
    m_installed = apps;
    select(m_current);
}

/* The installed applications, then the list's that are not installed: never dropped, said so. */
void PnvRoutingListsDialog::fillApps(const PnvRoutingList &list)
{
    const QSignalBlocker block(m_apps);
    QStringList shown;

    m_apps->clear();
    for (const PnvApplication &a : std::as_const(m_installed)) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(a.icon, QIcon::fromTheme(QStringLiteral("application-x-executable"))),
                                         a.name, m_apps);
        item->setData(Qt::UserRole, a.id);
        item->setToolTip(a.id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(list.apps.contains(a.id) ? Qt::Checked : Qt::Unchecked);
        // Started through the session bus, in its unit with every other activated service (12.6).
        if (!pnv_app_followed(a.id.toUtf8().constData())) {
            item->setText(i18nc("@item an application in a list", "%1 (cannot be followed)", a.name));
            item->setToolTip(i18nc("@info:tooltip", "Plasma starts this application through the session bus, where "
                                                    "plasma-nm-vpn cannot tell it apart: it follows the mode."));
            if (!list.apps.contains(a.id))
                item->setFlags(item->flags() & ~(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled));
        } else if (a.flatpak) {
            item->setText(i18nc("@item an application in a list", "%1 (Flatpak)", a.name));
        }
        shown << a.id;
    }
    for (const QString &id : list.apps) {
        if (shown.contains(id))
            continue;
        auto *item = new QListWidgetItem(i18nc("@item an application in a list", "%1 (not installed)", id), m_apps);
        item->setData(Qt::UserRole, id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }
}

/* The checked ids in the list's order, the newly checked after them. */
QStringList PnvRoutingListsDialog::checkedApps(const QStringList &before) const
{
    QStringList checked, out;
    for (int i = 0; i < m_apps->count(); i++)
        if (m_apps->item(i)->checkState() == Qt::Checked)
            checked << m_apps->item(i)->data(Qt::UserRole).toString();
    for (const QString &id : before)
        if (checked.contains(id))
            out << id;
    for (const QString &id : std::as_const(checked))
        if (!out.contains(id))
            out << id;
    return out;
}

void PnvRoutingListsDialog::select(int row)
{
    m_current = -1;
    const bool any = row >= 0 && row < m_lists.size();
    for (QWidget *w : {static_cast<QWidget *>(m_name), static_cast<QWidget *>(m_purpose),
                       static_cast<QWidget *>(m_domains), static_cast<QWidget *>(m_subnets),
                       static_cast<QWidget *>(m_apps), static_cast<QWidget *>(m_appSearch)})
        w->setEnabled(any);
    const PnvRoutingList list = any ? m_lists.at(row) : PnvRoutingList();
    m_name->setText(list.name);
    m_purpose->setCurrentIndex(list.direct ? 0 : 1);
    m_domains->setPlainText(list.domains.join(QLatin1Char('\n')));
    m_subnets->setPlainText(list.subnets.join(QLatin1Char('\n')));
    fillApps(list);
    m_current = any ? row : -1;
    refresh();
}

void PnvRoutingListsDialog::store()
{
    if (m_current < 0 || m_current >= m_lists.size())
        return;
    PnvRoutingList &list = m_lists[m_current];
    list.name = m_name->text().trimmed();
    list.direct = m_purpose->currentIndex() == 0;
    list.domains = lines(m_domains);
    list.subnets = lines(m_subnets);
    list.apps = checkedApps(list.apps);
    refresh();
}

QStringList PnvRoutingListsDialog::problems(const PnvRoutingList &list, const QList<PnvRoutingList> &all)
{
    QStringList out;
    const QString title = list.name.isEmpty() ? i18nc("@info a list without a name", "A list") : list.name;
    // The names go into routing-lists, comma-separated: no commas, at most 64 characters.
    if (list.name.isEmpty())
        out << i18nc("@info", "A list needs a name.");
    else if (list.name.contains(QLatin1Char(',')) || list.name.size() > 64)
        out << i18nc("@info", "%1: a name has at most 64 characters and no commas.", list.name);
    if (std::count_if(all.cbegin(), all.cend(), [&](const PnvRoutingList &l) { return l.name == list.name; }) > 1)
        out << i18nc("@info", "%1: two lists have this name.", list.name);
    const struct {
        const char *key;
        QStringList entries;
        QString label;
    } checks[] = {
        {"direct-domains", list.domains, i18nc("@label", "%1, domains", title)},
        {"direct-subnets", list.subnets, i18nc("@label", "%1, addresses and subnets", title)},
        {"direct-apps", list.apps, i18nc("@label", "%1, applications", title)},
    };
    // One application goes one way (11.14), an alias included (11.18), each kind's own (12.11).
    const auto among = [&list](const QStringList &apps, const QString &a) {
        const QByteArray id = a.toUtf8();
        for (const QString &b : apps) {
            const QByteArray other = b.toUtf8();
            if (list.direct ? pnv_app_same(other.constData(), id.constData(), PNV_SCHEMA_VERSION)
                            : pnv_app_same(id.constData(), other.constData(), PNV_SCHEMA_VERSION))
                return true;
        }
        return false;
    };
    for (const QString &a : list.apps)
        for (const PnvRoutingList &other : all)
            if (other.direct != list.direct && among(other.apps, a)) {
                out << i18nc("@info", "%1: %2 cannot go both directly and through the VPN; %3 sends it the other way.",
                             title, a, other.name);
                break;
            }
    for (const auto &c : checks) {
        g_auto(PnvProblem) problem = {};
        const QByteArray value = c.entries.join(QStringLiteral(", ")).toUtf8();
        if (!pnv_check_field(PNV_SERVICE_HYSTERIA2, c.key, value.constData(), nullptr, &problem))
            out << pnvProblemMessage(problem, c.label);
    }
    return out;
}

void PnvRoutingListsDialog::setTelegramNetworks(const QStringList &networks, const QDateTime &fetched)
{
    m_telegramNetworks = networks;
    m_telegramFetched = fetched;
    refresh();
}

void PnvRoutingListsDialog::refresh()
{
    {
        const bool telegram = std::any_of(m_installed.cbegin(), m_installed.cend(), [](const PnvApplication &a) {
            return !pnv_app_followed(a.id.toUtf8().constData());
        });
        const QStringList subnets = m_current >= 0 ? m_lists.at(m_current).subnets : QStringList();
        const qsizetype have = std::count_if(m_telegramNetworks.cbegin(), m_telegramNetworks.cend(),
                                             [&](const QString &n) { return subnets.contains(n); });
        m_telegram->setVisible(telegram);
        m_telegramNote->setVisible(telegram);
        m_telegram->setText(have ? i18nc("@action:button", "Update Telegram's Networks in This List")
                                 : i18nc("@action:button", "Add Telegram's Networks to This List"));
        m_telegram->setEnabled(m_current >= 0 && !m_telegramNetworks.isEmpty() && have < m_telegramNetworks.size());
        m_telegramNote->setText(
            m_telegramNetworks.isEmpty()
                ? i18nc("@info", "Telegram cannot be followed as Plasma starts it. Its networks are fetched with the "
                                 "routing lists, while a connection routes by a mode; then they can be added here.")
                : i18nc("@info %1 date", "Telegram cannot be followed as Plasma starts it: its networks in a list "
                                         "send it this list's way instead. From core.telegram.org, fetched %1.",
                        QLocale().toString(m_telegramFetched.date(), QLocale::ShortFormat)));
    }
    QStringList all, browsers;
    for (const PnvRoutingList &l : std::as_const(m_lists)) {
        all << problems(l, m_lists);
        for (const PnvApplication &a : std::as_const(m_installed))
            if (l.direct && a.browser && l.apps.contains(a.id) && !browsers.contains(a.name))
                browsers << a.name;
    }
    m_appWarning->setText(browsers.isEmpty()
                              ? QString()
                              : i18ncp("@info", "%2 is a browser: every site it opens goes past the VPN, also with "
                                                "“All traffic through the VPN”.",
                                       "%2 are browsers: every site they open goes past the VPN, also with “All "
                                       "traffic through the VPN”.",
                                       browsers.size(), browsers.join(QStringLiteral(", "))));
    m_appWarning->setVisible(!browsers.isEmpty());
    if (m_unreadable)
        return;
    m_problems->setText(all.join(QLatin1Char('\n')));
    m_buttons->button(QDialogButtonBox::Save)->setEnabled(all.isEmpty());
}

void PnvRoutingListsDialog::accept()
{
    QString error;
    QStringList changed;

    store();
    if (m_unreadable)
        return;
    for (const PnvRoutingList &l : std::as_const(m_lists))
        if (!problems(l, m_lists).isEmpty())
            return;
    if (!PnvRoutingLists::save(m_lists, &error)) {
        m_problems->setText(i18nc("@info", "Your lists could not be saved: %1", error));
        return;
    }
    for (const PnvRoutingList &l : std::as_const(m_lists)) {
        auto old = std::find_if(m_saved.cbegin(), m_saved.cend(), [&](const PnvRoutingList &s) { return s.name == l.name; });
        if (old != m_saved.cend() && !(*old == l))
            changed << l.name;
    }
    const QStringList profiles = changed.isEmpty() ? QStringList() : PnvRoutingLists::profilesUsing(changed);
    if (!profiles.isEmpty()) {
        const bool update = m_confirm
            ? m_confirm(profiles)
            : QMessageBox::question(this, i18nc("@title:window", "Update Connections"),
                                    i18ncp("@info", "The connection %2 uses a list you changed. Update it now?",
                                           "%1 connections use lists you changed: %2. Update them now?",
                                           profiles.size(), profiles.join(QStringLiteral(", "))))
                == QMessageBox::Yes;
        if (update) {
            QStringList skipped;
            PnvRoutingLists::updateProfiles(m_lists, changed, &skipped);
            if (!skipped.isEmpty() && !m_confirm)
                QMessageBox::information(this, i18nc("@title:window", "Update Connections"),
                                         i18nc("@info", "Not updated: %1. They also use lists you do not have, or "
                                                        "NetworkManager refused the change.",
                                               skipped.join(QStringLiteral(", "))));
        }
    }
    QDialog::accept();
}
