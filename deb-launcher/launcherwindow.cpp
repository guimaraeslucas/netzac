#include "launcherwindow.h"

#include "debianmigration.h"
#include "i18n.h"
#include "netzac_version.h"

#include <QApplication>
#include <QButtonGroup>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace
{

    QFont selectLauncherFont(const QString &preferred, int pixelSize, bool bold = false)
    {
        const QStringList famList = QFontDatabase::families();
        const QSet<QString> available(famList.begin(), famList.end());
        QFont font;
        if (available.contains(preferred))
            font = QFont(preferred);
        else if (available.contains(QStringLiteral("ZacOS 9 System")))
            font = QFont(QStringLiteral("ZacOS 9 System"));
        else if (available.contains(QStringLiteral("ZacOS 9 Views")))
            font = QFont(QStringLiteral("ZacOS 9 Views"));
        else if (available.contains(QStringLiteral("Cloecoal")))
            font = QFont(QStringLiteral("Cloecoal"));
        else
            font = QFont(QStringLiteral("Sans Serif"));
        font.setPixelSize(pixelSize);
        font.setBold(bold);
        font.setStyleStrategy(QFont::NoAntialias);
        return font;
    }

    QPushButton *makeLauncherButton(const QString &text, bool isDefault, QWidget *parent)
    {
        auto *btn = new QPushButton(text, parent);
        btn->setIcon(QIcon());
        btn->setFont(selectLauncherFont(QStringLiteral("ZacOS 9 System"), 11, isDefault));
        btn->setMinimumWidth(86);
        btn->setFixedHeight(isDefault ? 28 : 24);
        btn->setAutoDefault(isDefault);
        btn->setDefault(isDefault);
        return btn;
    }

} // namespace

LauncherProgressBar::LauncherProgressBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(16);
    setMinimumWidth(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_timer.setInterval(60);
    connect(&m_timer, &QTimer::timeout, this, &LauncherProgressBar::advanceStripe);
}

void LauncherProgressBar::setValue(int value)
{
    m_value = qBound(0, value, 100);
    update();
}

void LauncherProgressBar::setIndeterminate(bool indeterminate)
{
    if (m_indeterminate == indeterminate)
        return;
    m_indeterminate = indeterminate;
    if (m_indeterminate)
    {
        m_timer.start();
    }
    else
    {
        m_timer.stop();
        m_stripeOffset = 0;
    }
    update();
}

void LauncherProgressBar::advanceStripe()
{
    m_stripeOffset = (m_stripeOffset + 1) % 12;
    update();
}

void LauncherProgressBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const QColor windowCol = palette().color(QPalette::Window);
    const QColor buttonCol = palette().color(QPalette::Button);
    const QColor highlightCol = palette().color(QPalette::Active, QPalette::Highlight);
    const bool isDark = buttonCol.lightness() < 128;

    const int w = width();
    const int h = height();
    if (w < 8 || h < 8)
        return;

    p.fillRect(rect(), windowCol);
    p.setPen(isDark ? QColor(QStringLiteral("#444444")) : QColor(QStringLiteral("#bbbbbb")));
    p.drawLine(0, 0, w - 2, 0);
    p.drawLine(0, 0, 0, h - 2);
    p.setPen(isDark ? QColor(QStringLiteral("#555555")) : QColor(QStringLiteral("#ffffff")));
    p.drawLine(1, h - 1, w - 1, h - 1);
    p.drawLine(w - 1, 1, w - 1, h - 1);

    p.setPen(QColor(QStringLiteral("#000000")));
    p.drawRect(1, 1, w - 3, h - 3);

    const QRect inner(2, 2, w - 4, h - 4);
    const int innerW = inner.width();
    const int innerH = inner.height();
    if (innerW <= 0 || innerH <= 0)
        return;

    const QColor troughBg = isDark ? QColor(QStringLiteral("#2c2c2c")) : QColor(QStringLiteral("#cccccc"));
    const QColor troughHi = isDark ? QColor(QStringLiteral("#3a3a3a")) : QColor(QStringLiteral("#dddddd"));
    const QColor troughLo = isDark ? QColor(QStringLiteral("#1e1e1e")) : QColor(QStringLiteral("#999999"));
    p.fillRect(inner, troughBg);
    p.setPen(troughLo);
    p.drawLine(inner.left(), inner.top(), inner.right(), inner.top());
    p.drawLine(inner.left(), inner.top(), inner.left(), inner.bottom());
    p.setPen(troughHi);
    p.drawLine(inner.left(), inner.bottom(), inner.right(), inner.bottom());
    p.drawLine(inner.right(), inner.top(), inner.right(), inner.bottom());

    QColor baseAccent = highlightCol.isValid() ? highlightCol : QColor(QStringLiteral("#9999cc"));
    const bool neutral = baseAccent.saturation() < 12;
    const QColor specular = isDark ? baseAccent.lighter(150) : QColor(QStringLiteral("#eeeeee"));

    auto blend = [](const QColor &a, const QColor &b, double t)
    {
        return QColor(
            int(a.red() + (b.red() - a.red()) * t),
            int(a.green() + (b.green() - a.green()) * t),
            int(a.blue() + (b.blue() - a.blue()) * t));
    };

    QColor ramp[10];
    const QColor midCol = neutral ? QColor(QStringLiteral("#888888")) : baseAccent;
    const QColor darkCol = midCol.darker(155);
    const QColor darkMid = midCol.darker(122);
    const QColor lightCol = midCol.lighter(118);
    const QColor brightCol = blend(midCol, specular, 0.65);

    ramp[0] = darkMid;
    ramp[1] = midCol;
    ramp[2] = lightCol;
    ramp[3] = brightCol;
    ramp[4] = specular;
    ramp[5] = brightCol;
    ramp[6] = lightCol;
    ramp[7] = midCol;
    ramp[8] = darkMid;
    ramp[9] = darkCol;

    if (m_indeterminate)
    {
        p.save();
        p.setClipRect(inner);
        for (int y = 0; y < innerH; ++y)
        {
            const int rIdx = qBound(0, (y * 10) / qMax(1, innerH), 9);
            const QColor stripeDark = ramp[rIdx];
            for (int x = 0; x < innerW; ++x)
            {
                const int phase = (x + y + m_stripeOffset) % 12;
                p.setPen(phase < 6 ? stripeDark : specular);
                p.drawPoint(inner.left() + x, inner.top() + y);
            }
        }
        p.restore();
        return;
    }

    const int fillW = qRound((double(m_value) / 100.0) * innerW);
    if (fillW <= 0)
        return;

    const int clampedFill = qMin(fillW, innerW);
    for (int row = 0; row < innerH; ++row)
    {
        const int rIdx = qBound(0, (row * 10) / qMax(1, innerH), 9);
        p.setPen(ramp[rIdx]);
        p.drawLine(inner.left(), inner.top() + row, inner.left() + clampedFill - 1, inner.top() + row);
    }

    if (clampedFill >= 2)
    {
        p.setPen(darkCol);
        p.drawLine(
            inner.left() + clampedFill - 1, inner.top(),
            inner.left() + clampedFill - 1, inner.bottom());
    }

    if (clampedFill < innerW)
    {
        const int sepX = inner.left() + clampedFill;
        p.setPen(QColor(QStringLiteral("#000000")));
        p.drawLine(sepX, inner.top(), sepX, inner.bottom());
        if (sepX + 1 <= inner.right())
        {
            p.setPen(isDark ? QColor(QStringLiteral("#141414")) : QColor(QStringLiteral("#666666")));
            p.drawLine(sepX + 1, inner.top(), sepX + 1, inner.bottom());
        }
        if (sepX + 2 <= inner.right())
        {
            p.setPen(isDark ? QColor(QStringLiteral("#202020")) : QColor(QStringLiteral("#999999")));
            p.drawLine(sepX + 2, inner.top(), sepX + 2, inner.bottom());
        }
    }
}

LauncherWindow::LauncherWindow(
    Mode mode,
    FlatpakRunner::InstallScope detectedScope,
    const QString &debVersion,
    const QStringList &forwardedArgs,
    bool allowInitialMigration,
    QWidget *parent)
    : QDialog(parent), m_mode(mode), m_scope(detectedScope == FlatpakRunner::InstallScope::None
                                                 ? FlatpakRunner::InstallScope::User
                                                 : detectedScope),
      m_debVersion(debVersion), m_forwardedArgs(forwardedArgs), m_allowInitialMigration(allowInitialMigration), m_runner(new FlatpakRunner(this))
{
    setWindowTitle(
        m_mode == Mode::FirstInstall
            ? ztr("Install Netzac Navigator")
            : ztr("Updating Netzac Navigator"));
    setWindowIcon(QIcon(QStringLiteral(":/netzac-launcher/netzac.svg")));
    setPalette(QApplication::palette());
    setFont(sysFont());
    setMinimumWidth(m_mode == Mode::FirstInstall ? 520 : 440);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 14);
    root->setSpacing(10);

    // Header row with Netzac icon + title + version
    auto *headerRow = new QHBoxLayout();
    headerRow->setSpacing(12);

    auto *iconLbl = new QLabel(this);
    const QPixmap logoPm = QIcon(QStringLiteral(":/netzac-launcher/netzac.svg")).pixmap(48, 48);
    iconLbl->setPixmap(logoPm);
    iconLbl->setFixedSize(48, 48);
    headerRow->addWidget(iconLbl, 0, Qt::AlignTop);

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(3);

    auto *titleLbl = new QLabel(
        m_mode == Mode::FirstInstall
            ? ztr("Netzac Navigator Setup")
            : ztr("Updating Netzac Navigator..."),
        this);
    titleLbl->setFont(sysFont(true));
    titleCol->addWidget(titleLbl);

    const QString displayVersion = m_debVersion.isEmpty()
                                       ? QStringLiteral(NETZAC_VERSION_DISPLAY)
                                       : (m_debVersion.startsWith(QLatin1Char('v')) ? m_debVersion : QLatin1Char('v') + m_debVersion);
    auto *verLbl = new QLabel(
        ztr("Version %1 — ZacOS 9 / Debian Trixie Edition").arg(displayVersion),
        this);
    verLbl->setFont(viewsFont());
    titleCol->addWidget(verLbl);

    headerRow->addLayout(titleCol, 1);
    root->addLayout(headerRow);

    auto *topSep = new QFrame(this);
    topSep->setFrameShape(QFrame::HLine);
    topSep->setFrameShadow(QFrame::Sunken);
    root->addWidget(topSep);

    if (m_mode == Mode::FirstInstall)
    {
        auto *explainLbl = new QLabel(
            ztr("Netzac requires the latest Qt6 WebEngine. To avoid compatibility issues with Debian Trixie, starting from v1.0.18 Netzac runs as a Flatpak package."),
            this);
        explainLbl->setFont(sysFont());
        explainLbl->setWordWrap(true);
        root->addWidget(explainLbl);

        auto *privacyLbl = new QLabel(
            ztr("Netzac does not monitor user browsing and is built to guarantee a safe, private experience."),
            this);
        privacyLbl->setFont(sysFont(true));
        privacyLbl->setWordWrap(true);
        root->addWidget(privacyLbl);

        auto *processLbl = new QLabel(
            ztr("This setup adds the official Netzac Flatpak repository and downloads Netzac Navigator automatically."),
            this);
        processLbl->setFont(viewsFont());
        processLbl->setWordWrap(true);
        root->addWidget(processLbl);

        m_scopeBox = new QWidget(this);
        auto *scopeLay = new QVBoxLayout(m_scopeBox);
        scopeLay->setContentsMargins(0, 4, 0, 2);
        scopeLay->setSpacing(6);

        auto *scopeGroup = new QButtonGroup(this);

        auto makeScopeCard = [&](const QString &title,
                                 const QString &desc,
                                 bool checked,
                                 QRadioButton **outRadio)
        {
            auto *card = new QFrame(m_scopeBox);
            card->setFrameShape(QFrame::StyledPanel);
            card->setFrameShadow(QFrame::Sunken);
            auto *cardLay = new QVBoxLayout(card);
            cardLay->setContentsMargins(10, 8, 10, 8);
            cardLay->setSpacing(2);

            auto *radio = new QRadioButton(title, card);
            radio->setFont(sysFont(true));
            radio->setChecked(checked);
            scopeGroup->addButton(radio);
            cardLay->addWidget(radio);

            auto *sub = new QLabel(desc, card);
            sub->setFont(viewsFont());
            sub->setWordWrap(true);
            sub->setContentsMargins(20, 0, 0, 0);
            cardLay->addWidget(sub);

            *outRadio = radio;
            return card;
        };

        QFrame *userCard = makeScopeCard(
            ztr("Local User (Recommended)"),
            ztr("Installs only for your user account (--user). No administrator password is required."),
            true,
            &m_userRadio);
        QFrame *systemCard = makeScopeCard(
            ztr("System-Wide (All Users)"),
            ztr("Installs for all users on this computer (--system). Prompts once for an administrator password."),
            false,
            &m_systemRadio);

        scopeLay->addWidget(userCard);
        scopeLay->addWidget(systemCard);
        root->addWidget(m_scopeBox);
    }
    else
    {
        auto *updateInfoLbl = new QLabel(
            ztr("A newer Debian package was installed. Syncing your Netzac Flatpak installation before launching..."),
            this);
        updateInfoLbl->setFont(sysFont());
        updateInfoLbl->setWordWrap(true);
        root->addWidget(updateInfoLbl);
    }

    // Progress box
    auto *progRow = new QHBoxLayout();
    progRow->setSpacing(8);
    m_stageLbl = new QLabel(
        m_mode == Mode::FirstInstall
            ? ztr("Ready to install Netzac Navigator.")
            : ztr("Starting Flatpak update..."),
        this);
    m_stageLbl->setFont(sysFont());
    m_stageLbl->setWordWrap(true);
    progRow->addWidget(m_stageLbl, 1);

    m_percentLbl = new QLabel(this);
    m_percentLbl->setFont(viewsFont(true));
    m_percentLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    progRow->addWidget(m_percentLbl, 0);
    root->addLayout(progRow);

    m_progressBar = new LauncherProgressBar(this);
    root->addWidget(m_progressBar);

    const bool isDark = palette().color(QPalette::Button).lightness() < 128;
    m_errorLbl = new QLabel(this);
    m_errorLbl->setFont(viewsFont());
    m_errorLbl->setWordWrap(true);
    m_errorLbl->setStyleSheet(
        isDark ? QStringLiteral("color: #ff6666;") : QStringLiteral("color: #aa1111;"));
    m_errorLbl->hide();
    root->addWidget(m_errorLbl);

    // Collapsible log details
    auto *detailsHeaderRow = new QHBoxLayout();
    m_detailsBtn = makeLauncherButton(ztr("Show Details"), false, this);
    m_detailsBtn->setMinimumWidth(110);
    connect(m_detailsBtn, &QPushButton::clicked, this, &LauncherWindow::toggleDetails);
    detailsHeaderRow->addWidget(m_detailsBtn);
    detailsHeaderRow->addStretch(1);
    root->addLayout(detailsHeaderRow);

    m_logEdit = new QPlainTextEdit(this);
    m_logEdit->setReadOnly(true);
    m_logEdit->setFont(monoFont());
    m_logEdit->setMinimumHeight(140);
    m_logEdit->setMaximumHeight(180);
    m_logEdit->hide();
    root->addWidget(m_logEdit);

    // Bottom buttons
    auto *botSep = new QFrame(this);
    botSep->setFrameShape(QFrame::HLine);
    botSep->setFrameShadow(QFrame::Sunken);
    root->addWidget(botSep);

    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(8);
    m_launchCurrentBtn = makeLauncherButton(ztr("Launch Current"), false, this);
    m_launchCurrentBtn->hide();
    connect(m_launchCurrentBtn, &QPushButton::clicked, this, &LauncherWindow::launchCurrentAnyway);
    btnRow->addWidget(m_launchCurrentBtn);

    btnRow->addStretch(1);

    m_cancelBtn = makeLauncherButton(ztr("Cancel"), false, this);
    connect(m_cancelBtn, &QPushButton::clicked, this, &LauncherWindow::reject);
    btnRow->addWidget(m_cancelBtn);

    m_primaryBtn = makeLauncherButton(
        m_mode == Mode::FirstInstall ? ztr("Install and Run") : ztr("Retry"),
        true,
        this);
    connect(m_primaryBtn, &QPushButton::clicked, this, &LauncherWindow::startAction);
    btnRow->addWidget(m_primaryBtn);
    root->addLayout(btnRow);

    connect(m_runner, &FlatpakRunner::stageChanged, this, [this](const QString &stage)
            { m_stageLbl->setText(stage); });
    connect(m_runner, &FlatpakRunner::indeterminateChanged, this, [this](bool ind)
            {
        m_progressBar->setIndeterminate(ind);
        if (ind)
            m_percentLbl->clear(); });
    connect(m_runner, &FlatpakRunner::progressChanged, this, [this](int pct)
            {
        m_progressBar->setValue(pct);
        m_percentLbl->setText(QStringLiteral("%1%").arg(pct)); });
    connect(m_runner, &FlatpakRunner::logLineReceived, this, [this](const QString &line)
            { m_logEdit->appendPlainText(line); });
    connect(m_runner, &FlatpakRunner::finished, this, &LauncherWindow::onRunnerFinished);

    if (m_mode == Mode::Updating)
    {
        m_primaryBtn->hide();
        QTimer::singleShot(150, this, &LauncherWindow::startAction);
    }

    adjustSize();
}

QFont LauncherWindow::sysFont(bool bold) const
{
    return selectLauncherFont(QStringLiteral("ZacOS 9 System"), 11, bold);
}

QFont LauncherWindow::viewsFont(bool bold) const
{
    return selectLauncherFont(QStringLiteral("ZacOS 9 Views"), 9, bold);
}

QFont LauncherWindow::monoFont() const
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPixelSize(11);
    return f;
}

void LauncherWindow::setScopeCardsEnabled(bool enabled)
{
    if (m_scopeBox)
        m_scopeBox->setEnabled(enabled);
}

void LauncherWindow::startAction()
{
    if (m_installSucceeded)
    {
        launchCurrentAnyway();
        return;
    }
    if (m_runner->isRunning())
        return;

    m_errorLbl->hide();
    m_errorLbl->clear();
    m_launchCurrentBtn->hide();
    m_primaryBtn->setEnabled(false);
    setScopeCardsEnabled(false);

    if (m_mode == Mode::FirstInstall)
    {
        m_scope = (m_systemRadio && m_systemRadio->isChecked())
                      ? FlatpakRunner::InstallScope::System
                      : FlatpakRunner::InstallScope::User;
        m_primaryBtn->setText(ztr("Installing..."));
        m_runner->startInstall(m_scope);
    }
    else
    {
        m_primaryBtn->hide();
        m_runner->startUpdate(m_scope);
    }
}

void LauncherWindow::performInitialMigrationIfNeeded()
{
    if (!m_allowInitialMigration)
        return;
    m_allowInitialMigration = false;
    if (shouldMigrateDebianUserDataToFlatpak(false))
    {
        m_stageLbl->setText(ztr("Migrating existing Netzac settings..."));
        QApplication::processEvents();
        migrateDebianUserDataToFlatpak(false);
    }
    FlatpakRunner::markInstallerRun();
}

void LauncherWindow::onRunnerFinished(int exitCode, const QString &errorSummary)
{
    if (exitCode == 0)
    {
        m_installSucceeded = true;
        performInitialMigrationIfNeeded();
        if (!m_debVersion.isEmpty())
            FlatpakRunner::writeSyncedDebVersion(m_debVersion);
        m_stageLbl->setText(ztr("Launching Netzac Navigator..."));
        if (!FlatpakRunner::launchFlatpakDetached(m_scope, m_forwardedArgs))
        {
            m_errorLbl->setText(ztr("Netzac installed successfully, but failed to launch."));
            m_errorLbl->show();
            m_primaryBtn->setText(ztr("Launch"));
            m_primaryBtn->setEnabled(true);
            m_primaryBtn->show();
            adjustSize();
            return;
        }
        accept();
        return;
    }

    m_progressBar->setIndeterminate(false);
    m_progressBar->setValue(0);
    m_percentLbl->clear();
    m_stageLbl->setText(
        m_mode == Mode::FirstInstall
            ? ztr("Installation could not be completed.")
            : ztr("Update could not be completed."));
    m_errorLbl->setText(errorSummary);
    m_errorLbl->show();

    setScopeCardsEnabled(true);
    m_primaryBtn->setText(ztr("Retry"));
    m_primaryBtn->setEnabled(true);
    m_primaryBtn->show();
    if (m_mode == Mode::Updating)
        m_launchCurrentBtn->show();

    adjustSize();
}

void LauncherWindow::toggleDetails()
{
    m_detailsVisible = !m_detailsVisible;
    m_logEdit->setVisible(m_detailsVisible);
    m_detailsBtn->setText(m_detailsVisible ? ztr("Hide Details") : ztr("Show Details"));
    adjustSize();
}

void LauncherWindow::launchCurrentAnyway()
{
    performInitialMigrationIfNeeded();
    FlatpakRunner::launchFlatpakDetached(m_scope, m_forwardedArgs);
    accept();
}

void LauncherWindow::reject()
{
    if (m_runner && m_runner->isRunning())
        m_runner->cancel();
    QDialog::reject();
}
