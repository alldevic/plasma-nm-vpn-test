// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QDialog>

#include "applications.h"
#include "routinglists.h"

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

// The user's named lists (9.15): a name, direct or through the VPN, domains and subnets one a line, checked by the
// 2.2 validators. Saving writes the user's file and offers to update the profiles that use a changed list. Export
// writes the lists to a file; import (10.13) shows what it changes and applies it to the dialog, which Save keeps.
class PNV_WIDGETS_EXPORT PnvRoutingListsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PnvRoutingListsDialog(QWidget *parent = nullptr);
    ~PnvRoutingListsDialog() override;

    // The messages for a list that the validators or the name rules reject; empty when it is valid. For tests.
    static QStringList problems(const PnvRoutingList &list, const QList<PnvRoutingList> &all);
    // For tests: the applications the dialog offers instead of the installed ones.
    void setInstalled(const QList<PnvApplication> &apps);
    // For tests: the question before profiles are updated; by default a message box.
    void setUpdateConfirmation(std::function<bool(const QStringList &profiles)> confirm);
    // What an import changes, a sentence each: lists new, removed or going the other way, entries added and removed,
    // and how far the direct lists' subnets reach then against the bounds of the downloaded direct list in caps
    // (lists.conf). past: they reach further than before and past those bounds, which needs an explicit confirmation.
    static QStringList changes(const QList<PnvRoutingList> &before, const QList<PnvRoutingList> &after,
                               const QList<QPair<QString, QString>> &renamed, const QString &caps, bool *past);
    // The buttons' work after their file dialogs; a refused file or a failed write is shown under the form.
    bool importFile(const QString &path, bool replace = false);
    bool exportFile(const QString &path);
    // For tests: the question before an import applies; by default a preview that also offers to replace.
    void setImportConfirmation(std::function<bool(const QStringList &changes, bool past)> confirm);
    // Telegram's networks the lists timer fetched (12.13b), and when; read from the lists' store by default.
    void setTelegramNetworks(const QStringList &networks, const QDateTime &fetched);

    void accept() override;

private:
    void select(int row);
    void store();
    void refresh();
    bool preview(const QList<PnvRoutingList> &imported, bool *replace);
    void setLists(const QList<PnvRoutingList> &lists);
    void fillApps(const PnvRoutingList &list);
    QStringList checkedApps(const QStringList &before) const;

    QList<PnvRoutingList> m_lists, m_saved;
    int m_current = -1;
    bool m_unreadable = false;
    QListWidget *m_names;
    QLineEdit *m_name;
    QComboBox *m_purpose;
    QPlainTextEdit *m_domains, *m_subnets;
    QLineEdit *m_appSearch;
    QListWidget *m_apps;
    QLabel *m_appWarning;
    QPushButton *m_telegram;
    QLabel *m_telegramNote;
    QStringList m_telegramNetworks;
    QDateTime m_telegramFetched;
    QList<PnvApplication> m_installed;
    QLabel *m_problems;
    QDialogButtonBox *m_buttons;
    std::function<bool(const QStringList &)> m_confirm;
    std::function<bool(const QStringList &, bool)> m_confirmImport;
};
