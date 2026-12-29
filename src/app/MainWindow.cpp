#include "MainWindow.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "net/GameClient.h"
#include "overlays/Dialogs.h"
#include "overlays/GameSetup.h"
#include "overlays/QuickSetup.h"
#include "pages/AuthPage.h"
#include "pages/GamePage.h"
#include "pages/HomePage.h"
#include "pages/MinesweeperPage.h"
#include "pages/OnlinePage.h"
#include "pages/ProfilePage.h"
#include "pages/SettingsPage.h"
#include "pages/SpadesPage.h"
#include "pages/UnoPage.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLibraryInfo>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QStyle>
#include <QTranslator>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace plota {

// The cached background behind every page. A change of mood fades in.
class MainWindow::Backdrop : public QWidget {
public:
    using QWidget::QWidget;

    void setLook(int style, const QColor& tint)
    {
        if (style == m_style && tint == m_tint)
            return;
        m_style = style;
        m_tint = tint;
        m_cache = QPixmap();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const qreal dpr = devicePixelRatioF();
        const QSize pixels = (QSizeF(size()) * dpr).toSize();
        if (m_cache.size() != pixels) {
            m_cache = QPixmap(pixels);
            m_cache.setDevicePixelRatio(dpr);
            QPainter cp(&m_cache);
            theme::paintBackdrop(cp, QRectF(rect()), m_style, m_tint);
        }
        QPainter p(this);
        p.drawPixmap(0, 0, m_cache);
    }

private:
    QPixmap m_cache;
    int m_style = 0;
    QColor m_tint;
};

namespace {

QTranslator* g_appTranslator = nullptr;
QTranslator* g_qtTranslator = nullptr;

constexpr int kSidebarWidth = 244;
constexpr int kRailWidth = 74;

} // namespace

void applyLanguage(const QString& code)
{
    if (g_appTranslator) {
        qApp->removeTranslator(g_appTranslator);
        delete g_appTranslator;
        g_appTranslator = nullptr;
    }
    if (g_qtTranslator) {
        qApp->removeTranslator(g_qtTranslator);
        delete g_qtTranslator;
        g_qtTranslator = nullptr;
    }
    if (code == QLatin1String("fa")) {
        g_appTranslator = new QTranslator(qApp);
        if (g_appTranslator->load(QStringLiteral(":/i18n/plota_fa.qm")))
            qApp->installTranslator(g_appTranslator);
        g_qtTranslator = new QTranslator(qApp);
        const QStringList dirs = { QLibraryInfo::path(QLibraryInfo::TranslationsPath),
                                   QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("translations")) };
        bool loaded = false;
        for (const QString& dir : dirs) {
            for (const QString& name : { QStringLiteral("qt_fa"), QStringLiteral("qtbase_fa") }) {
                if (!loaded && g_qtTranslator->load(name, dir)) {
                    qApp->installTranslator(g_qtTranslator);
                    loaded = true;
                }
            }
        }
        QApplication::setLayoutDirection(Qt::RightToLeft);
        QLocale::setDefault(QLocale(QLocale::Persian, QLocale::Iran));
    } else {
        QApplication::setLayoutDirection(Qt::LeftToRight);
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }
}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_client(new GameClient(this))
{
    setWindowTitle(QStringLiteral("Plota"));
    setMinimumSize(1120, 720);
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        resize(std::min(1440, int(avail.width() * 0.9)), std::min(900, int(avail.height() * 0.9)));
    } else {
        resize(1360, 860);
    }
    buildUi();
    connect(&app(), &AppContext::userChanged, this, &MainWindow::onUserChanged);
    connect(&app(), &AppContext::statsChanged, this, &MainWindow::updateUserChip);
    connect(&app(), &AppContext::settingsChanged, this, &MainWindow::updateBackdrop);
    auto* full = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(full, &QShortcut::activated, this, &MainWindow::toggleFullScreen);
}

MainWindow::~MainWindow() = default;

QWidget* MainWindow::host() const
{
    return m_root;
}

void MainWindow::buildUi()
{
    m_root = new Backdrop(this);
    m_rail = false;
    m_railHidden.clear();
    auto* rootLayout = new QVBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    m_top = new FadeStack(m_root);
    m_auth = new AuthPage(m_top);
    m_shell = buildShell();
    m_top->addWidget(m_auth);
    m_top->addWidget(m_shell);
    rootLayout->addWidget(m_top);
    setCentralWidget(m_root);
    updateBackdrop();
    m_top->setCurrentWidget(app().currentUser() ? m_shell : static_cast<QWidget*>(m_auth));
    if (app().currentUser()) {
        updateUserChip();
        m_home->refresh();
    }
}

QWidget* MainWindow::buildShell()
{
    auto* shell = new QWidget;
    auto* layout = new QHBoxLayout(shell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* sidebar = new QFrame(shell);
    m_sidebar = sidebar;
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setFixedWidth(kSidebarWidth);
    auto* sl = new QVBoxLayout(sidebar);
    sl->setContentsMargins(18, 22, 18, 18);
    sl->setSpacing(6);
    auto* brand = new QHBoxLayout;
    brand->setSpacing(12);
    brand->addWidget(new LogoWidget(42, sidebar));
    auto* brandText = new QVBoxLayout;
    brandText->setSpacing(0);
    auto* name = new QLabel(QStringLiteral("Plota"), sidebar);
    name->setFont(theme::font(17, QFont::Black));
    alignLeading(name);
    brandText->addWidget(name);
    auto* slogan = makeLabel(tr("Game hub"), QStringLiteral("muted"), sidebar);
    brandText->addWidget(slogan);
    brand->addLayout(brandText, 1);
    m_railHidden << name << slogan;
    sl->addLayout(brand);
    sl->addSpacing(22);

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);
    const struct {
        Page page;
        icons::Icon icon;
        QString text;
    } items[] = {
        { Page::Home, icons::Icon::Games, tr("Games") },
        { Page::Online, icons::Icon::Online, tr("Play online") },
        { Page::Profile, icons::Icon::Profile, tr("Profile") },
        { Page::Leaderboard, icons::Icon::Trophy, tr("Leaderboard") },
        { Page::Settings, icons::Icon::Settings, tr("Settings") },
    };
    m_nav.clear();
    for (const auto& item : items) {
        auto* b = makeButton(item.text, QStringLiteral("nav"), item.icon, true, sidebar);
        b->setCheckable(true);
        b->setIconSize(QSize(20, 20));
        b->setProperty("label", item.text);
        m_navGroup->addButton(b);
        m_nav.insert(item.page, b);
        sl->addWidget(b);
        const Page page = item.page;
        connect(b, &QPushButton::clicked, this, [this, page] { navigate(page); });
    }
    sl->addStretch();

    auto* chip = makeCard(sidebar);
    m_chip = chip;
    auto* cl = new QHBoxLayout(chip);
    cl->setContentsMargins(10, 10, 6, 10);
    cl->setSpacing(10);
    m_chipAvatar = new AvatarWidget(38, chip);
    cl->addWidget(m_chipAvatar);
    auto* chipText = new QVBoxLayout;
    chipText->setSpacing(0);
    m_chipName = new QLabel(chip);
    alignLeading(m_chipName);
    m_chipName->setFont(theme::font(10, QFont::Bold));
    m_chipSub = makeLabel(QString(), QStringLiteral("muted"), chip);
    chipText->addWidget(m_chipName);
    chipText->addWidget(m_chipSub);
    cl->addLayout(chipText, 1);
    auto* signOut = makeIconButton(icons::Icon::Logout, tr("Sign out"), chip);
    signOut->setProperty("variant", QStringLiteral("ghost"));
    cl->addWidget(signOut);
    m_railHidden << m_chipName << m_chipSub << signOut;
    sl->addWidget(chip);
    layout->addWidget(sidebar);

    m_pages = new FadeStack(shell);
    m_home = new HomePage(m_pages);
    m_online = new OnlinePage(m_client, m_pages);
    m_profile = new ProfilePage(m_pages);
    m_leaderboard = new LeaderboardPage(m_pages);
    m_settings = new SettingsPage(m_pages);
    m_game = new GamePage(m_pages);
    m_mines = new MinesweeperPage(m_pages);
    m_spades = new SpadesPage(m_pages);
    m_uno = new UnoPage(m_pages);
    for (QWidget* page : std::initializer_list<QWidget*> { m_home, m_online, m_profile, m_leaderboard, m_settings, m_game, m_mines, m_spades, m_uno })
        m_pages->addWidget(page);
    layout->addWidget(m_pages, 1);

    connect(m_home, &HomePage::gameChosen, this, &MainWindow::openSetup);
    connect(m_home, &HomePage::dailyChosen, this, [this] {
        m_mines->openMode(MinesweeperPage::Mode::Daily);
        navigate(Page::Minesweeper);
    });
    connect(m_home, &HomePage::stageChosen, this, [this](int stage) {
        m_mines->startStage(stage);
        navigate(Page::Minesweeper);
    });
    connect(m_home, &HomePage::matchChosen, this, [this](GameKind kind, int level) {
        SessionConfig cfg = makeSessionConfig(kind, MatchMode::Ai, level, 0, 0, 0);
        cfg.coach = app().coachEnabled();
        startGame(cfg);
    });
    connect(m_online, &OnlinePage::matchStarted, this, [this](const SessionConfig& cfg) {
        m_game->startOnline(cfg, m_client);
        navigate(Page::Game);
    });
    for (PlayPage* page : std::initializer_list<PlayPage*> { m_game, m_mines, m_spades, m_uno }) {
        connect(page, &PlayPage::exitRequested, this, &MainWindow::leavePlayPage);
        connect(page, &PlayPage::immersiveToggled, this, &MainWindow::toggleFullScreen);
        connect(page, &PlayPage::ambienceChanged, this, &MainWindow::updateBackdrop);
    }
    connect(m_online, &OnlinePage::unoStarted, this, [this](const QJsonObject& start) {
        m_uno->startOnline(m_client, start);
        navigate(Page::Uno);
    });
    connect(m_profile, &ProfilePage::replayRequested, this, [this](const MatchRecord& record) {
        m_game->startReplay(record);
        navigate(Page::Game);
    });
    connect(m_settings, &SettingsPage::languageChanged, this, [this](const QString& code) {
        applyLanguage(code);
        QMetaObject::invokeMethod(this, [this] { rebuildUi(); }, Qt::QueuedConnection);
    });
    connect(signOut, &QPushButton::clicked, this, [this] {
        showConfirm(host(), tr("Sign out?"), tr("You will need your password to sign in again."), tr("Sign out"), false, [this] {
            m_client->disconnectFromServer();
            app().signOut();
        });
    });
    return shell;
}

PlayPage* MainWindow::playPage(Page page) const
{
    switch (page) {
    case Page::Game: return m_game;
    case Page::Minesweeper: return m_mines;
    case Page::Spades: return m_spades;
    case Page::Uno: return m_uno;
    default: return nullptr;
    }
}

void MainWindow::leavePlayPage(bool toLobby)
{
    if (toLobby) {
        m_online->returnToLobby();
        m_pending = Page::Online;
    }
    const Page target = playPage(m_pending) ? Page::Home : m_pending;
    m_current = Page::Home; // allow leaving the play page
    navigate(target);
}

void MainWindow::rebuildUi()
{
    const Page page = playPage(m_current) ? Page::Home : m_current;
    QWidget* old = takeCentralWidget();
    m_client->disconnect();
    m_client->disconnectFromServer();
    buildUi();
    if (old)
        old->deleteLater();
    if (app().currentUser()) {
        m_current = Page::Home;
        navigate(page);
    }
}

void MainWindow::navigate(Page page)
{
    PlayPage* playing = playPage(m_current);
    if (playing && page != m_current && playing->isMatchInProgress()) {
        m_pending = page;
        playing->requestExit();
        if (QPushButton* b = m_nav.value(Page::Home))
            b->setChecked(false);
        return;
    }
    m_pending = page;
    QWidget* target = nullptr;
    switch (page) {
    case Page::Home:
        m_home->refresh();
        target = m_home;
        break;
    case Page::Online:
        m_online->activate();
        target = m_online;
        break;
    case Page::Profile:
        m_profile->refresh();
        target = m_profile;
        break;
    case Page::Leaderboard:
        m_leaderboard->refresh();
        target = m_leaderboard;
        break;
    case Page::Settings:
        m_settings->refresh();
        target = m_settings;
        break;
    case Page::Game:
        target = m_game;
        break;
    case Page::Minesweeper:
        target = m_mines;
        break;
    case Page::Spades:
        target = m_spades;
        break;
    case Page::Uno:
        target = m_uno;
        break;
    }
    m_current = page;
    app().setMusicContext(page == Page::Minesweeper                     ? MusicMood::Focus
                          : (page == Page::Spades || page == Page::Uno) ? MusicMood::Lounge
                                                                        : MusicMood::Ambient);
    for (auto it = m_nav.begin(); it != m_nav.end(); ++it)
        it.value()->setChecked(it.key() == page || (playPage(page) && it.key() == Page::Home));
    if (m_immersive && !playPage(page))
        setImmersive(false);
    m_pages->setCurrentAnimated(target);
    setRail(playPage(page) != nullptr);
    updateBackdrop();
}

void MainWindow::setRail(bool on)
{
    if (on == m_rail || !m_sidebar)
        return;
    m_rail = on;
    m_sidebar->setFixedWidth(on ? kRailWidth : kSidebarWidth);
    m_sidebar->layout()->setContentsMargins(on ? 14 : 18, 22, on ? 14 : 18, 18);
    for (QWidget* w : m_railHidden)
        w->setVisible(!on);
    m_chip->layout()->setContentsMargins(on ? 4 : 10, on ? 4 : 10, on ? 4 : 6, on ? 4 : 10);
    m_chip->layout()->setSpacing(on ? 0 : 10);
    m_chipAvatar->setToolTip(on ? m_chipName->text() : QString());
    for (QPushButton* b : m_nav) {
        const QString label = b->property("label").toString();
        b->setText(on ? QString() : label);
        b->setToolTip(on ? label : QString());
        b->setProperty("rail", on);
        b->style()->unpolish(b);
        b->style()->polish(b);
    }
}

void MainWindow::setImmersive(bool on)
{
    if (on == m_immersive)
        return;
    m_immersive = on;
    m_sidebar->setVisible(!on);
    for (Page page : { Page::Game, Page::Minesweeper, Page::Spades, Page::Uno })
        playPage(page)->setImmersive(on);
    if (on) {
        m_wasMaximized = isMaximized();
        showFullScreen();
        Toast::show(host(), tr("Full screen - press Esc or F11 to go back"));
    } else if (m_wasMaximized) {
        showMaximized();
    } else {
        showNormal();
    }
}

void MainWindow::toggleFullScreen()
{
    if (playPage(m_current) || m_immersive) {
        setImmersive(!m_immersive);
        return;
    }
    if (isFullScreen())
        m_wasMaximized ? showMaximized() : showNormal();
    else {
        m_wasMaximized = isMaximized();
        showFullScreen();
    }
}

void MainWindow::updateBackdrop()
{
    const PlayPage* page = app().currentUser() ? playPage(m_current) : nullptr;
    m_root->setLook(app().backdrop(), page ? page->ambience() : QColor());
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && isFullScreen()) {
        toggleFullScreen();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::startGame(const SessionConfig& config)
{
    m_game->startSession(config);
    navigate(Page::Game);
}

void MainWindow::startMinesweeper(int level, bool noGuess)
{
    m_mines->startNew(level, noGuess);
    navigate(Page::Minesweeper);
}

void MainWindow::startSpades(int level, int targetScore)
{
    m_spades->startGame(level, targetScore);
    navigate(Page::Spades);
}

void MainWindow::startUno(int opponents, int level, int targetScore, bool stacking)
{
    uno::Rules rules;
    rules.targetScore = targetScore;
    rules.stacking = stacking;
    m_uno->startLocal(opponents, level, rules);
    navigate(Page::Uno);
}

void MainWindow::openSetup(GameKind kind)
{
    if (kind == GameKind::Uno) {
        openUnoSetup(
            host(), [this](int opponents, int level, int target, bool stacking) { startUno(opponents, level, target, stacking); },
            [this] {
                m_online->preselectGame(GameKind::Uno);
                navigate(Page::Online);
            });
        return;
    }
    if (kind == GameKind::Minesweeper) {
        openMinesweeperSetup(host(), [this](MinesweeperPage::Mode mode) {
            m_mines->openMode(mode);
            navigate(Page::Minesweeper);
        });
        return;
    }
    if (kind == GameKind::Spades) {
        openSpadesSetup(host(), [this](int level, int target) { startSpades(level, target); });
        return;
    }
    auto* overlay = new GameSetupOverlay(host(), kind);
    connect(overlay, &GameSetupOverlay::startRequested, this, &MainWindow::startGame);
    connect(overlay, &GameSetupOverlay::onlineRequested, this, [this](GameKind k) {
        m_online->preselectGame(k);
        navigate(Page::Online);
    });
    connect(overlay, &GameSetupOverlay::rulesRequested, this, [this](GameKind k) { showRules(host(), k); });
    overlay->open();
}

void MainWindow::onUserChanged()
{
    if (app().currentUser()) {
        updateUserChip();
        m_current = Page::Home;
        navigate(Page::Home);
        m_top->setCurrentAnimated(m_shell);
    } else {
        m_game->closeSession();
        m_mines->closeSession();
        m_spades->closeSession();
        m_uno->closeSession();
        m_client->disconnectFromServer();
        m_auth->reset();
        m_top->setCurrentAnimated(m_auth);
    }
}

void MainWindow::updateUserChip()
{
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    m_chipAvatar->setPerson(user->displayName, QColor(user->avatarColor));
    m_chipName->setText(user->displayName);
    m_chipSub->setText(tr("Rating %1").arg(user->overallRating()));
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        app().sound().setSuspended(isMinimized()); // music fades out while minimised
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    applyDarkTitleBar();
}

void MainWindow::applyDarkTitleBar()
{
#ifdef Q_OS_WIN
    if (m_titleBarStyled || QGuiApplication::platformName() != QLatin1String("windows"))
        return;
    m_titleBarStyled = true;
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const COLORREF caption = RGB(0x0B, 0x11, 0x24);
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR (Windows 11) */, &caption, sizeof(caption));
#endif
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    m_client->disconnectFromServer();
    QMainWindow::closeEvent(event);
}

} // namespace plota
