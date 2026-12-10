// SPDX-License-Identifier: MIT
// What the editors in the core packages share (6.3–6.5): the form with the kill switch banner and the groups of
// blocks, the secret fields, saving into the vpn setting, and the prompt kded6 shows. It uses plasma-nm's API, so
// it is built into each editor, not into the widget library.
#pragma once

#include <NetworkManagerQt/VpnSetting>

#include "authblock.h"
#include "block.h"
#include "importwidget.h"
#include "passwordfield.h"
#include "settingwidget.h"

class KMessageWidget;
class PnvManagedBanner;
class QComboBox;
class QLabel;
class QScrollArea;
class QVBoxLayout;

QLabel *pnvBuddyLabel(const QString &text, QWidget *buddy);

// A choice from a value list: the entries in file order, the first one for an empty value (the lists put the
// core's default first); a value outside the list stays, for the validator to name.
class PnvChoice
{
public:
    static void fill(QComboBox *box, const QStringList &entries);
    static void select(QComboBox *box, const QString &value);
};

class PnvEditorWidget : public SettingWidget
{
    Q_OBJECT
public:
    PnvEditorWidget(const QString &service, const NetworkManager::VpnSetting::Ptr &setting, QWidget *parent);

    void loadConfig(const NetworkManager::Setting::Ptr &setting) override;
    void loadSecrets(const NetworkManager::Setting::Ptr &setting) override;
    QVariantMap setting() const override;
    bool isValid() const override;
    QSize sizeHint() const override;

protected:
    // A titled group of blocks, in the order of the calls.
    void addGroup(const QString &title, const QList<PnvBlock *> &blocks);
    // A masked secret field with the storage choices; optional ones also offer "not required".
    PasswordField *secretField(const QString &key, bool optional);
    // The "Authentication" block for a secret field, checking its value.
    PnvAuthBlock *authBlock(const QString &label, const QString &key, PasswordField *field);
    // The storage written for a secret; editors override it where another field decides.
    virtual PasswordField::PasswordOption secretOption(const QString &key, const PasswordField *field) const;
    // "Paste link or config" and "Open File…" (6.7), with the lists the editor's daemon loads; "Export…" (6.8) for a
    // protocol with a link format.
    void addImport(const QList<PnvImportWidget::ListFile> &lists, bool withExport = true);
    // Called at the end of the subclass constructor, once the fields exist.
    void finish(const NetworkManager::VpnSetting::Ptr &setting);

public:
    // The form in the format import reads (6.8); also what the test driver calls, by name.
    Q_INVOKABLE QString exportText(bool withSecrets) const;
    Q_INVOKABLE bool exportToFile(const QString &path, bool withSecrets) const;
    // Fills the form from an import; asks first if the form already has fields filled in. False if declined.
    bool applyImport(const NMStringMap &data, const NMStringMap &secrets);
    // For tests: the question before an import replaces filled-in fields.
    void setImportConfirmation(std::function<bool()> confirm);

protected:

    QString m_service;

private:
    bool filled() const;

    QScrollArea *m_scroll;
    PnvManagedBanner *m_managed;
    QString m_userName; // kept on save: "(auto)"'s marker (12.14)
    KMessageWidget *m_tooNew;
    QVBoxLayout *m_content;
    QList<PnvBlock *> m_blocks;
    QList<QPair<QString, PasswordField *>> m_secrets;
    QStringList m_optional;
    std::function<bool()> m_confirm;
    QList<PnvImportWidget::ListFile> m_lists;
};

// The prompt kded6 shows for a secret asked every time or rejected: the secrets NM names in its hints, otherwise
// those neither stored nor marked not required.
struct PnvPromptSecret {
    QString key;
    QString label;
    QString onlyWith; // asked only if this vpn.data key is set
};

class PnvAuthWidget : public SettingWidget
{
    Q_OBJECT
public:
    PnvAuthWidget(const NetworkManager::VpnSetting::Ptr &setting, const QStringList &hints,
                  const QList<PnvPromptSecret> &secrets, QWidget *parent);

    QVariantMap setting() const override;
    bool isValid() const override;

private:
    QList<QPair<QString, PasswordField *>> m_fields;
};
