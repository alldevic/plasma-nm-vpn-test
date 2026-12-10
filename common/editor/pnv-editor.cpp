// SPDX-License-Identifier: MIT
#include "pnv-editor.h"

#include <KLocalizedString>
#include <KMessageWidget>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include "exportdialog.h"
#include "killswitchbanner.h"
#include "managedbanner.h"
#include "pnv-profile.h"
#include "pnv-secrets.h"

void PnvChoice::fill(QComboBox *box, const QStringList &entries)
{
    // Values of the core, shown as they are.
    for (const QString &entry : entries)
        box->addItem(entry, entry);
}

void PnvChoice::select(QComboBox *box, const QString &value)
{
    if (value.isEmpty()) {
        box->setCurrentIndex(box->count() > 0 ? 0 : -1);
        return;
    }
    int index = box->findData(value);
    if (index < 0) {
        box->addItem(value, value);
        index = box->count() - 1;
    }
    box->setCurrentIndex(index);
}

QLabel *pnvBuddyLabel(const QString &text, QWidget *buddy)
{
    auto *label = new QLabel(text);
    label->setBuddy(buddy);
    if (qobject_cast<PasswordField *>(buddy))
        pnvNameSecretField(buddy, text);
    return label;
}

PnvEditorWidget::PnvEditorWidget(const QString &service, const NetworkManager::VpnSetting::Ptr &setting, QWidget *parent)
    : SettingWidget(setting, parent)
    , m_service(service)
{
    // plasma-nm's dialog does not grow with the form: the groups scroll instead of being squeezed.
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setFocusPolicy(Qt::NoFocus); // no Tab stop of its own before the first field
    m_scroll->setWidgetResizable(true);
    auto *content = new QWidget(m_scroll);
    m_scroll->setWidget(content);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_scroll);
    m_content = new QVBoxLayout(content);
    m_content->addWidget(new PnvKillSwitchBanner(content));
    m_content->addWidget(m_managed = new PnvManagedBanner(content));
    m_tooNew = new KMessageWidget(content);
    m_tooNew->setObjectName(QStringLiteral("tooNew"));
    m_tooNew->setMessageType(KMessageWidget::Error);
    m_tooNew->setWordWrap(true);
    m_tooNew->setCloseButtonVisible(false);
    m_tooNew->hide();
    m_content->addWidget(m_tooNew);
}

// plasma-nm sizes the tab by this hint, between 600 and 800 pixels; a scroll area's own hint stops short of its content.
QSize PnvEditorWidget::sizeHint() const
{
    return {m_scroll->widget()->sizeHint().width() + m_scroll->verticalScrollBar()->sizeHint().width(),
            SettingWidget::sizeHint().height()};
}

void PnvEditorWidget::addGroup(const QString &title, const QList<PnvBlock *> &blocks)
{
    auto *box = new QGroupBox(title);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    for (PnvBlock *block : blocks) {
        layout->addWidget(block);
        m_blocks.append(block);
        connect(block, &PnvBlock::changed, this, [this] {
            Q_EMIT validChanged(isValid());
        });
    }
    m_content->addWidget(box);
}

PasswordField *PnvEditorWidget::secretField(const QString &key, bool optional)
{
    auto *field = new PasswordField;
    field->setObjectName(key);
    field->setPasswordModeEnabled(true);
    field->setPasswordOptionsEnabled(true);
    field->setPasswordNotRequiredEnabled(optional);
    m_secrets.append({key, field});
    if (optional)
        m_optional.append(key);
    return field;
}

PnvAuthBlock *PnvEditorWidget::authBlock(const QString &label, const QString &key, PasswordField *field)
{
    auto *block = new PnvAuthBlock(m_service, label, field, key, [field] {
        return field->text();
    });
    connect(field, &PasswordField::textChanged, block, &PnvAuthBlock::secretChanged);
    return block;
}

PasswordField::PasswordOption PnvEditorWidget::secretOption(const QString &, const PasswordField *field) const
{
    return field->passwordOption();
}

void PnvEditorWidget::addImport(const QList<PnvImportWidget::ListFile> &lists, bool withExport)
{
    m_lists = lists;
    auto *box = new QGroupBox(withExport ? i18nc("@title:group", "Import and Export") : i18nc("@title:group", "Import"));
    auto *layout = new QVBoxLayout(box);
    layout->addWidget(new PnvImportWidget(m_service, lists, [this](const NMStringMap &data, const NMStringMap &secrets) {
        return applyImport(data, secrets);
    }));
    // Under the kill switch and subscription banners, above the groups.
    m_content->insertWidget(2, box);
    if (!withExport)
        return;
    auto *exportButton = new QPushButton(QIcon::fromTheme(QStringLiteral("document-export")),
                                         i18nc("@action:button", "Export…"), box);
    exportButton->setObjectName(QStringLiteral("exportButton"));
    layout->addWidget(exportButton, 0, Qt::AlignLeft);
    connect(exportButton, &QPushButton::clicked, this, [this] {
        NetworkManager::VpnSetting vpn;
        vpn.fromMap(setting());
        PnvExportDialog dialog(m_service, vpn.data(), vpn.secrets(), m_lists, this);
        dialog.exec();
    });
}

QString PnvEditorWidget::exportText(bool withSecrets) const
{
    NetworkManager::VpnSetting vpn;
    vpn.fromMap(setting());
    return pnvExport(m_service, vpn.data(), vpn.secrets(), withSecrets, m_lists).text;
}

bool PnvEditorWidget::exportToFile(const QString &path, bool withSecrets) const
{
    return pnvWriteExport(path, exportText(withSecrets), withSecrets, nullptr);
}

void PnvEditorWidget::setImportConfirmation(std::function<bool()> confirm)
{
    m_confirm = std::move(confirm);
}

// A server or a secret already entered.
bool PnvEditorWidget::filled() const
{
    NMStringMap data;
    for (PnvBlock *block : m_blocks)
        block->write(data);
    if (!data.value(QStringLiteral("server")).isEmpty())
        return true;
    for (const auto &[key, field] : m_secrets)
        if (!field->text().isEmpty())
            return true;
    return false;
}

bool PnvEditorWidget::applyImport(const NMStringMap &data, const NMStringMap &secrets)
{
    if (filled()) {
        const bool replace = m_confirm ? m_confirm()
                                       : QMessageBox::question(this, i18nc("@title:window", "Replace the Fields?"),
                                                               i18nc("@info", "The imported settings replace the ones in the form."))
                == QMessageBox::Yes;
        if (!replace)
            return false;
    }
    for (PnvBlock *block : std::as_const(m_blocks))
        block->load(data);
    // The storage stays the field's default; an optional secret the import has none of is not required.
    for (const auto &[key, field] : std::as_const(m_secrets)) {
        field->setText(secrets.value(key));
        if (secrets.value(key).isEmpty() && m_optional.contains(key))
            field->setPasswordOption(PasswordField::NotRequired);
    }
    Q_EMIT validChanged(isValid());
    slotWidgetChanged();
    return true;
}

void PnvEditorWidget::finish(const NetworkManager::VpnSetting::Ptr &setting)
{
    m_content->addStretch();
    if (setting)
        loadConfig(setting);
    watchChangedSetting();
}

void PnvEditorWidget::loadConfig(const NetworkManager::Setting::Ptr &setting)
{
    const NMStringMap data = setting.staticCast<NetworkManager::VpnSetting>()->data();
    for (PnvBlock *block : std::as_const(m_blocks))
        block->load(data);
    for (const auto &[key, field] : std::as_const(m_secrets))
        pnvLoadSecretOption({key, field}, data);
    loadSecrets(setting);
    m_userName = setting.staticCast<NetworkManager::VpnSetting>()->username();
    m_managed->check(m_service, data, m_userName);
    // The form writes only the keys it knows: saving a newer release's profile would drop the rest silently (11.1).
    const uint schema = data.value(QStringLiteral("schema"), QStringLiteral("1")).toUInt();
    if (schema > PNV_SCHEMA_VERSION) {
        m_tooNew->setText(i18nc("@info", "This connection was made by a newer version of plasma-nm-vpn (schema %1; this one "
                                         "knows %2). Saving it here would drop the settings this version does not know, so "
                                         "it cannot be saved here.",
                                schema, PNV_SCHEMA_VERSION));
        m_tooNew->show();
    }
}

void PnvEditorWidget::loadSecrets(const NetworkManager::Setting::Ptr &setting)
{
    const NMStringMap secrets = setting.staticCast<NetworkManager::VpnSetting>()->secrets();
    for (const auto &[key, field] : std::as_const(m_secrets))
        if (secrets.contains(key))
            field->setText(secrets.value(key));
}

// The oldest schema that holds the data: what needs nothing newer stays readable by the 0.1.0 daemon (8.5).
static guint schemaNeeded(const QString &service, const NMStringMap &data)
{
    g_autoptr(GHashTable) table = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    for (auto it = data.cbegin(); it != data.cend(); ++it)
        g_hash_table_insert(table, g_strdup(it.key().toUtf8().constData()), g_strdup(it.value().toUtf8().constData()));
    return pnv_profile_schema_needed(service.toUtf8().constData(), table);
}

QVariantMap PnvEditorWidget::setting() const
{
    NetworkManager::VpnSetting vpn;
    vpn.setServiceType(m_service);
    NMStringMap data, secrets;
    for (PnvBlock *block : m_blocks)
        block->write(data);
    data.insert(QStringLiteral("schema"), QString::number(schemaNeeded(m_service, data)));
    for (const auto &[key, field] : m_secrets)
        pnvWriteSecret({key, field}, secretOption(key, field), data, secrets);
    vpn.setData(data);
    vpn.setSecrets(secrets);
    if (!m_userName.isEmpty())
        vpn.setUsername(m_userName);
    // plasma-nm replaces the whole vpn setting with this one, so persistent is written on every save.
    vpn.setPersistent(true);
    return vpn.toMap();
}

bool PnvEditorWidget::isValid() const
{
    if (!m_tooNew->isHidden())
        return false;
    for (PnvBlock *block : m_blocks)
        if (!block->isValid())
            return false;
    return true;
}

PnvAuthWidget::PnvAuthWidget(const NetworkManager::VpnSetting::Ptr &setting, const QStringList &hints,
                             const QList<PnvPromptSecret> &secrets, QWidget *parent)
    : SettingWidget(setting, hints, parent)
{
    const NMStringMap data = setting->data();
    const NMStringMap stored = setting->secrets();
    auto *form = new QFormLayout(this);
    for (const PnvPromptSecret &secret : secrets) {
        if (!secret.onlyWith.isEmpty() && data.value(secret.onlyWith).isEmpty())
            continue;
        const NetworkManager::Setting::SecretFlags flags(data.value(secret.key + QLatin1String("-flags")).toInt());
        const bool needed = hints.contains(secret.key)
            || (!flags.testFlag(NetworkManager::Setting::NotRequired) && stored.value(secret.key).isEmpty());
        if (!needed)
            continue;
        auto *field = new PasswordField(this);
        field->setObjectName(secret.key);
        field->setPasswordModeEnabled(true);
        form->addRow(pnvBuddyLabel(secret.label, field), field);
        connect(field, &PasswordField::textChanged, this, &PnvAuthWidget::slotWidgetChanged);
        m_fields.append({secret.key, field});
    }
    watchChangedSetting();
}

QVariantMap PnvAuthWidget::setting() const
{
    NMStringMap secrets;
    for (const auto &[key, field] : m_fields)
        secrets.insert(key, field->text());
    NetworkManager::VpnSetting vpn;
    vpn.setSecrets(secrets);
    return vpn.toMap();
}

bool PnvAuthWidget::isValid() const
{
    for (const auto &[key, field] : m_fields)
        if (field->text().isEmpty())
            return false;
    return true;
}
