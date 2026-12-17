#pragma once

#include "flatpakrunner.h"

#include <QDialog>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;

class LauncherProgressBar : public QWidget {
    Q_OBJECT

public:
    explicit LauncherProgressBar(QWidget *parent = nullptr);

    void setValue(int value);
    void setIndeterminate(bool indeterminate);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void advanceStripe();

private:
    int m_value = 0;
    bool m_indeterminate = false;
    int m_stripeOffset = 0;
    QTimer m_timer;
};

class LauncherWindow : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        FirstInstall,
        Updating,
    };

    LauncherWindow(
        Mode mode,
        FlatpakRunner::InstallScope detectedScope,
        const QString &debVersion,
        const QStringList &forwardedArgs,
        bool allowInitialMigration,
        QWidget *parent = nullptr);

public slots:
    void reject() override;

private slots:
    void startAction();
    void onRunnerFinished(int exitCode, const QString &errorSummary);
    void toggleDetails();
    void launchCurrentAnyway();

private:
    void setScopeCardsEnabled(bool enabled);
    void performInitialMigrationIfNeeded();
    QFont sysFont(bool bold = false) const;
    QFont viewsFont(bool bold = false) const;
    QFont monoFont() const;

    Mode m_mode;
    FlatpakRunner::InstallScope m_scope;
    QString m_debVersion;
    QStringList m_forwardedArgs;
    bool m_allowInitialMigration = false;
    FlatpakRunner *m_runner = nullptr;

    QWidget *m_scopeBox = nullptr;
    QRadioButton *m_userRadio = nullptr;
    QRadioButton *m_systemRadio = nullptr;

    QLabel *m_stageLbl = nullptr;
    QLabel *m_percentLbl = nullptr;
    LauncherProgressBar *m_progressBar = nullptr;
    QLabel *m_errorLbl = nullptr;

    QPushButton *m_detailsBtn = nullptr;
    QPlainTextEdit *m_logEdit = nullptr;

    QPushButton *m_primaryBtn = nullptr;
    QPushButton *m_launchCurrentBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    bool m_detailsVisible = false;
    bool m_installSucceeded = false;
};
