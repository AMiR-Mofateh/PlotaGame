#include "SettingsPage.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "overlays/Dialogs.h"
#include "widgets/CardThemePicker.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/TileGrid.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QUrl>
#include <QVBoxLayout>

namespace plota {

namespace {

QWidget* settingRow(const QString& title, const QString& description, QWidget* control)
{
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 6, 0, 6);
    l->setSpacing(16);
    auto* texts = new QVBoxLayout;
    texts->setSpacing(2);
    texts->addStretch(); // title and description stay together next to a tall control
    texts->addWidget(makeLabel(title, QStringLiteral("h3")));
    if (!description.isEmpty()) {
        auto* d = makeLabel(description, QStringLiteral("muted"));
        d->setWordWrap(true);
        texts->addWidget(d);
    }
    texts->addStretch();
    l->addLayout(texts, 1);
    l->addWidget(control, 0, Qt::AlignVCenter);
    return w;
}

QFrame* section(const QString& title, QVBoxLayout*& body)
{
    auto* card = makeCard();
    body = new QVBoxLayout(card);
    body->setContentsMargins(22, 18, 22, 18);
    body->setSpacing(6);
    body->addWidget(makeLabel(title, QStringLiteral("h2")));
    return card;
}

} // namespace

SettingsPage::SettingsPage(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);
    auto* content = new QWidget;
    scroll->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(36, 30, 36, 30);
    layout->setSpacing(16);
    layout->addWidget(makeLabel(tr("Settings"), QStringLiteral("title")));

    QVBoxLayout* body = nullptr;
    layout->addWidget(section(tr("Appearance"), body));
    m_language = new SegmentedControl;
    m_language->addOption(QStringLiteral("English"), QStringLiteral("en"));
    m_language->addOption(QStringLiteral("\u0641\u0627\u0631\u0633\u06CC"), QStringLiteral("fa"));
    m_language->setFixedWidth(260);
    body->addWidget(settingRow(tr("Language"), tr("Switch the interface between English and Persian."), m_language));
    m_animation = new SegmentedControl;
    m_animation->addOption(tr("Off"), 0);
    m_animation->addOption(tr("Normal"), 1);
    m_animation->addOption(tr("Fast"), 2);
    m_animation->setFixedWidth(300);
    body->addWidget(settingRow(tr("Animations"), tr("Piece movement, page transitions and effects."), m_animation));
    m_backdrop = new TileGrid(theme::kBackdrops, 46, 8);
    m_backdrop->setCount(theme::kBackdrops);
    m_backdrop->setFixedWidth(430);
    m_backdrop->setPainter([](QPainter& p, const TileGrid::Tile& tile) {
        const QRectF r = tile.rect.adjusted(2, 2, -2, -2);
        QPainterPath shape;
        shape.addRoundedRect(r, 10, 10);
        p.save();
        p.setClipPath(shape);
        theme::paintBackdrop(p, r, tile.index);
        theme::paintBackdropGlow(p, r, tile.index); // small swatches need a little more light
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(tile.current ? theme::kAccent : QColor(255, 255, 255, tile.hovered ? 120 : 46), tile.current ? 2.2 : 1));
        p.drawPath(shape);
    });
    m_backdrop->setToolTips([](int index) { return theme::backdropName(index); });
    connect(m_backdrop, &TileGrid::chosen, this, [this](int style) {
        m_backdrop->setCurrent(style);
        app().setBackdrop(style);
    });
    body->addWidget(settingRow(tr("Background"), tr("The mood of the whole app."), m_backdrop));
    m_cardTheme = new CardThemePicker;
    body->addWidget(settingRow(tr("Playing cards"), tr("The look of the deck in Spades: faces and backs."), m_cardTheme));

    layout->addWidget(section(tr("Sound"), body));
    m_sound = new ToggleSwitch;
    body->addWidget(settingRow(tr("Sound effects"), tr("Moves, captures, clock warnings and results."), m_sound));
    auto* volumeBox = new QWidget;
    auto* vl = new QHBoxLayout(volumeBox);
    vl->setContentsMargins(0, 0, 0, 0);
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 100);
    m_volume->setFixedWidth(200);
    auto* test = makeButton(tr("Test"), QStringLiteral("ghost"), icons::Icon::SoundOn, true);
    vl->addWidget(m_volume);
    vl->addWidget(test);
    body->addWidget(settingRow(tr("Volume"), QString(), volumeBox));
    m_music = new ToggleSwitch;
    body->addWidget(settingRow(tr("Background music"),
                               tr("Calm music generated live: lo-fi for Minesweeper, jazz for Spades, ambient everywhere else. "
                                  "Press M in any game to switch it on or off."),
                               m_music));
    m_musicVolume = new QSlider(Qt::Horizontal);
    m_musicVolume->setRange(0, 100);
    m_musicVolume->setFixedWidth(200);
    body->addWidget(settingRow(tr("Music volume"), QString(), m_musicVolume));
    m_musicStyle = new SegmentedControl;
    for (int style : { -1, int(MusicMood::Focus), int(MusicMood::Lounge), int(MusicMood::Ambient) })
        m_musicStyle->addOption(AppContext::musicStyleName(style), style);
    m_musicStyle->setFixedWidth(470);
    body->addWidget(settingRow(tr("Music style"), tr("Follow the game you are playing, or keep one style everywhere."), m_musicStyle));

    layout->addWidget(section(tr("Gameplay"), body));
    m_coach = new ToggleSwitch;
    body->addWidget(settingRow(tr("Coach"),
                               tr("In games against the computer: shows who is ahead, comments on your moves and asks before a big "
                                  "mistake. Such games are not rated."),
                               m_coach));
    connect(m_coach, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_loading)
            app().setCoachEnabled(on);
    });
    m_hints = new ToggleSwitch;
    body->addWidget(settingRow(tr("Show legal moves"), tr("Highlight where pieces can move on your turn."), m_hints));
    m_confirmResign = new ToggleSwitch;
    body->addWidget(settingRow(tr("Confirm before resigning"), tr("Ask before giving up a game."), m_confirmResign));

    layout->addWidget(section(tr("Data & privacy"), body));
    m_dataPath = makeLabel(QString(), QStringLiteral("muted"));
    m_dataPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_dataPath->setWordWrap(true);
    auto* openFolder = makeButton(tr("Open folder"), QString(), icons::Icon::Folder, true);
    body->addWidget(settingRow(tr("Data folder"), tr("Accounts (with salted PBKDF2 password hashes), statistics and settings are stored locally."), openFolder));
    body->addWidget(m_dataPath);
    auto* resetStats = makeButton(tr("Reset statistics"), QStringLiteral("danger"));
    body->addWidget(settingRow(tr("Reset my statistics"), tr("Clears your ratings, results and match history. This cannot be undone."), resetStats));

    layout->addWidget(section(tr("About Plota"), body));
    auto* about = new QHBoxLayout;
    about->setSpacing(16);
    about->addWidget(new LogoWidget(64));
    auto* aboutText = makeLabel(tr("<b>Plota %1</b><br>A hub of classic board games built with C++20 and Qt 6.<br>"
                                   "Originally a Term 1 Advanced Programming project by AmirMohammad Mofateh (client) and Mahdi Habibi (server).<br>"
                                   "Uses Qt (LGPLv3) and the Vazirmatn font (SIL OFL 1.1).")
                                    .arg(QStringLiteral(PLOTA_VERSION)),
                                QStringLiteral("dim"));
    aboutText->setWordWrap(true);
    aboutText->setTextFormat(Qt::RichText);
    about->addWidget(aboutText, 1);
    body->addLayout(about);
    auto* github = makeButton(tr("View on GitHub"), QString(), icons::Icon::Code, true);
    body->addWidget(github, 0, Qt::AlignLeading);
    layout->addStretch();

    connect(m_language, &SegmentedControl::currentIndexChanged, this, [this] {
        if (m_loading)
            return;
        const QString code = m_language->currentData().toString();
        app().setLanguage(code);
        emit languageChanged(code);
    });
    connect(m_animation, &SegmentedControl::currentIndexChanged, this, [this] {
        if (!m_loading)
            app().setAnimationSpeed(m_animation->currentData().toInt());
    });
    connect(m_sound, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_loading)
            app().setSoundEnabled(on);
        m_volume->setEnabled(on);
    });
    connect(m_volume, &QSlider::sliderReleased, this, [this] {
        app().setVolume(m_volume->value());
        app().play(Sfx::Notify);
    });
    connect(test, &QPushButton::clicked, this, [] { app().play(Sfx::Win); });
    connect(m_cardTheme, &CardThemePicker::themeChosen, this, [](int theme) {
        app().setCardTheme(theme);
        app().play(Sfx::Card);
    });
    connect(m_music, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_loading)
            app().setMusicEnabled(on);
    });
    connect(m_musicVolume, &QSlider::valueChanged, this, [this](int value) {
        if (!m_loading)
            app().setMusicVolume(value, !m_musicVolume->isSliderDown()); // live while dragging, saved on release
    });
    connect(m_musicVolume, &QSlider::sliderReleased, this, [this] { app().setMusicVolume(m_musicVolume->value()); });
    connect(m_musicStyle, &SegmentedControl::currentIndexChanged, this, [this] {
        if (!m_loading)
            app().setMusicStyle(m_musicStyle->currentData().toInt());
    });
    connect(m_hints, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_loading)
            app().setShowLegalHints(on);
    });
    connect(m_confirmResign, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_loading)
            app().setConfirmResign(on);
    });
    connect(openFolder, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(app().dataDir()));
    });
    connect(github, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/AMiR-Mofateh/PlotaGame")));
    });
    connect(resetStats, &QPushButton::clicked, this, [this] {
        showConfirm(window(), tr("Reset your statistics?"), tr("All ratings, results and replays of your account will be deleted."),
                    tr("Reset"), true, [this] {
                        if (UserProfile* user = app().currentUser()) {
                            app().users().resetStats(*user);
                            app().notifyStatsChanged();
                            Toast::show(window(), tr("Statistics cleared"), Toast::Success);
                        }
                    });
    });
}

void SettingsPage::refresh()
{
    m_loading = true;
    m_language->selectData(app().language());
    m_animation->selectData(app().animationSpeed());
    m_sound->setChecked(app().soundEnabled());
    m_volume->setValue(app().volume());
    m_volume->setEnabled(app().soundEnabled());
    m_cardTheme->setTheme(app().cardTheme());
    m_music->setChecked(app().musicEnabled());
    m_musicVolume->setValue(app().musicVolume());
    m_musicStyle->selectData(app().musicStyle());
    m_backdrop->setCurrent(app().backdrop());
    m_coach->setChecked(app().coachEnabled());
    m_hints->setChecked(app().showLegalHints());
    m_confirmResign->setChecked(app().confirmResign());
    m_dataPath->setText(app().dataDir());
    m_loading = false;
}

} // namespace plota
