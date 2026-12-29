#include "QuickSetup.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Theme.h"
#include "Icons.h"
#include "game/MinesweeperProgress.h"
#include "games/MinesweeperStages.h"
#include "overlays/Dialogs.h"
#include "widgets/CardThemePicker.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/GameArt.h"
#include "widgets/LevelPicker.h"
#include "widgets/TileGrid.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

namespace {

struct QuickSetup {
    Q_DECLARE_TR_FUNCTIONS(plota::QuickSetup)
};

QWidget* captioned(const QString& caption, QWidget* control)
{
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(makeLabel(caption, QStringLiteral("muted")));
    l->addWidget(control);
    return w;
}

// Shared header: artwork, title, tagline and a "How to play" link.
Overlay* makeDialog(QWidget* host, GameKind kind)
{
    const GameInfo& info = gameInfo(kind);
    auto* overlay = new Overlay(host, 560);
    auto* layout = overlay->body();
    auto* header = new QHBoxLayout;
    header->setSpacing(18);
    auto* art = new GameArtWidget(kind);
    art->setFixedSize(170, 112);
    header->addWidget(art);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    titles->addWidget(makeLabel(QuickSetup::tr("New game"), QStringLiteral("muted")));
    titles->addWidget(makeLabel(info.name(), QStringLiteral("h1")));
    auto* tagline = makeLabel(info.tagline(), QStringLiteral("dim"));
    tagline->setWordWrap(true);
    titles->addWidget(tagline);
    auto* rules = makeButton(QuickSetup::tr("How to play"), QStringLiteral("link"));
    rules->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    titles->addWidget(rules, 0, Qt::AlignLeading);
    titles->addStretch();
    header->addLayout(titles, 1);
    layout->addLayout(header);
    layout->addWidget(makeDivider());
    QObject::connect(rules, &QPushButton::clicked, overlay, [host, kind] { showRules(host, kind); });
    return overlay;
}

QHBoxLayout* buttonRow(Overlay* overlay, QPushButton** start)
{
    auto* row = new QHBoxLayout;
    auto* cancel = makeButton(QuickSetup::tr("Cancel"), QStringLiteral("ghost"));
    *start = makeButton(QuickSetup::tr("Start game"), QStringLiteral("primary"), icons::Icon::Play, true);
    row->addStretch();
    row->addWidget(cancel);
    row->addWidget(*start);
    QObject::connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    return row;
}

} // namespace

Overlay* openMinesweeperSetup(QWidget* host, std::function<void(MinesweeperPage::Mode mode)> onStart)
{
    auto* overlay = makeDialog(host, GameKind::Minesweeper);
    auto* layout = overlay->body();
    const UserProfile* user = app().currentUser();
    const int stage = mineprogress::nextStage(user);
    const qint64 today = mineprogress::today();
    const int streak = mineprogress::dailyStreak(user, today);
    const bool doneToday = mineprogress::dailyStars(user, today) > 0;

    struct Choice {
        icons::Icon icon;
        QColor color;
        QString title;
        QString text;
        QString badge;
    };
    const Choice choices[3] = {
        { icons::Icon::Trophy, QColor(0x86, 0xC5, 0x4E), QuickSetup::tr("Stages"),
          QuickSetup::tr("Sixty fields in six worlds, from a first walk to long chains of logic. Next: stage %1.").arg(stage),
          QStringLiteral("\u2605 %1/%2").arg(mineprogress::totalStars(user)).arg(3 * kMinesweeperStages) },
        { icons::Icon::Calendar, theme::kWarning, QuickSetup::tr("Field of the day"),
          doneToday ? QuickSetup::tr("Today is done. The last seven days stay open.")
                    : QuickSetup::tr("One field for everyone, a new one every day."),
          streak > 0 ? QuickSetup::tr("%1 in a row").arg(streak) : QString() },
        { icons::Icon::Flag, theme::kAccent, QuickSetup::tr("Classic"),
          QuickSetup::tr("Five sizes up to Nightmare, or your own. With or without luck, for the best time."), QString() },
    };
    auto* tiles = new TileGrid(1, 78, 10);
    tiles->setCount(3);
    tiles->setPainter([choices, tiles](QPainter& p, const TileGrid::Tile& tile) {
        const Choice& c = choices[tile.index];
        TileGrid::paintBase(p, tile, c.color, 14);
        const bool rtl = tiles->isRightToLeft();
        const QRectF r = tile.rect;
        const QRectF icon(rtl ? r.right() - 16 - 46 : r.left() + 16, r.center().y() - 23, 46, 46);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(c.color, 46));
        p.drawRoundedRect(icon, 13, 13);
        icons::paint(p, c.icon, icon.adjusted(11, 11, -11, -11), c.color);
        const QRectF text = rtl ? QRectF(r.left() + 16, r.top() + 11, r.width() - 94, r.height() - 20)
                                : QRectF(r.left() + 78, r.top() + 11, r.width() - 94, r.height() - 20);
        const Qt::Alignment lead = Qt::AlignLeading; // the painter mirrors it in right-to-left layouts
        p.setFont(theme::font(11.5, QFont::Bold));
        p.setPen(theme::kText);
        p.drawText(text, int(lead | Qt::AlignTop), c.title);
        if (!c.badge.isEmpty()) {
            p.setFont(theme::font(9.5, QFont::Bold));
            p.setPen(c.color.lighter(115));
            p.drawText(text, int(Qt::AlignTrailing | Qt::AlignTop), c.badge);
        }
        p.setFont(theme::font(9));
        p.setPen(theme::kTextDim);
        p.drawText(text.adjusted(0, 24, 0, 0), int(lead | Qt::AlignTop | Qt::TextWordWrap), c.text);
    });
    layout->addWidget(tiles);
    layout->addSpacing(4);
    auto* row = new QHBoxLayout;
    auto* cancel = makeButton(QuickSetup::tr("Cancel"), QStringLiteral("ghost"));
    row->addStretch();
    row->addWidget(cancel);
    layout->addLayout(row);
    QObject::connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    QObject::connect(tiles, &TileGrid::chosen, overlay, [overlay, onStart](int index) {
        static constexpr MinesweeperPage::Mode kModes[3] = { MinesweeperPage::Mode::Stages, MinesweeperPage::Mode::Daily, MinesweeperPage::Mode::Classic };
        overlay->dismiss(1);
        onStart(kModes[index]);
    });
    overlay->open();
    return overlay;
}

Overlay* openSpadesSetup(QWidget* host, std::function<void(int level, int targetScore)> onStart)
{
    auto* overlay = makeDialog(host, GameKind::Spades);
    auto* layout = overlay->body();
    auto* level = new LevelPicker(QStringLiteral("spades"));
    level->setLevel(app().value(QStringLiteral("spades/level"), level->level()).toInt());
    layout->addWidget(captioned(QuickSetup::tr("Difficulty"), level));
    auto* target = new SegmentedControl;
    for (int score : { 200, 300, 500 })
        target->addOption(QuickSetup::tr("%1 points").arg(score), score);
    if (!target->selectData(app().value(QStringLiteral("spades/target"), 300).toInt()))
        target->setCurrentIndex(1);
    layout->addWidget(captioned(QuickSetup::tr("Play to"), target));
    auto* cardTheme = new CardThemePicker;
    layout->addWidget(captioned(QuickSetup::tr("Card style"), cardTheme));
    QObject::connect(cardTheme, &CardThemePicker::themeChosen, overlay, [](int theme) { app().setCardTheme(theme); });
    auto* note = makeLabel(QuickSetup::tr("You (South) team up with North against West and East. All three computer players use the "
                              "chosen difficulty; results are rated with Elo."),
                           QStringLiteral("muted"));
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addSpacing(6);

    QPushButton* start = nullptr;
    layout->addLayout(buttonRow(overlay, &start));
    QObject::connect(start, &QPushButton::clicked, overlay, [overlay, level, target, onStart] {
        const int lv = level->level();
        const int score = target->currentData().toInt();
        app().setValue(QStringLiteral("spades/level"), lv);
        app().setValue(QStringLiteral("spades/target"), score);
        overlay->dismiss(1);
        onStart(lv, score);
    });
    overlay->open();
    return overlay;
}

Overlay* openUnoSetup(QWidget* host, std::function<void(int opponents, int level, int targetScore, bool stacking)> onStart,
                      std::function<void()> onOnline)
{
    auto* overlay = makeDialog(host, GameKind::Uno);
    auto* layout = overlay->body();
    auto* players = new SegmentedControl;
    for (int n = 2; n <= 8; ++n)
        players->addOption(QString::number(n), n);
    if (!players->selectData(app().value(QStringLiteral("uno/players"), 4).toInt()))
        players->setCurrentIndex(2);
    layout->addWidget(captioned(QuickSetup::tr("Players (you included)"), players));
    auto* level = new LevelPicker(QStringLiteral("uno"));
    level->setLevel(app().value(QStringLiteral("uno/level"), level->level()).toInt());
    layout->addWidget(captioned(QuickSetup::tr("Computer players"), level));
    auto* target = new SegmentedControl;
    target->addOption(QuickSetup::tr("One round"), 0);
    for (int score : { 200, 500 })
        target->addOption(QuickSetup::tr("%1 points").arg(score), score);
    if (!target->selectData(app().value(QStringLiteral("uno/target"), 500).toInt()))
        target->setCurrentIndex(2);
    layout->addWidget(captioned(QuickSetup::tr("Play to"), target));

    auto* row = new QHBoxLayout;
    auto* texts = new QVBoxLayout;
    texts->setSpacing(0);
    texts->addWidget(makeLabel(QuickSetup::tr("Stacking")));
    auto* detail = makeLabel(QuickSetup::tr("Answer a Draw Two or Wild Draw Four with another one and pass the penalty on"),
                             QStringLiteral("muted"));
    detail->setWordWrap(true);
    texts->addWidget(detail);
    row->addLayout(texts, 1);
    auto* stacking = new ToggleSwitch;
    stacking->setChecked(app().value(QStringLiteral("uno/stacking"), false).toBool());
    row->addWidget(stacking, 0, Qt::AlignVCenter);
    layout->addLayout(row);
    auto* note = makeLabel(QuickSetup::tr("Want to play with friends? Host or join a server under Play online and add computer "
                                          "players to fill the empty seats."),
                           QStringLiteral("muted"));
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addSpacing(6);

    auto* buttons = new QHBoxLayout;
    auto* online = makeButton(QuickSetup::tr("Play online"), QStringLiteral("ghost"), icons::Icon::Online, true);
    auto* cancel = makeButton(QuickSetup::tr("Cancel"), QStringLiteral("ghost"));
    auto* start = makeButton(QuickSetup::tr("Start game"), QStringLiteral("primary"), icons::Icon::Play, true);
    buttons->addWidget(online);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(start);
    layout->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    QObject::connect(online, &QPushButton::clicked, overlay, [overlay, onOnline] {
        overlay->dismiss(0);
        if (onOnline)
            onOnline();
    });
    QObject::connect(start, &QPushButton::clicked, overlay, [overlay, players, level, target, stacking, onStart] {
        const int n = players->currentData().toInt();
        const int lv = level->level();
        const int score = target->currentData().toInt();
        const bool stack = stacking->isChecked();
        app().setValue(QStringLiteral("uno/players"), n);
        app().setValue(QStringLiteral("uno/level"), lv);
        app().setValue(QStringLiteral("uno/target"), score);
        app().setValue(QStringLiteral("uno/stacking"), stack);
        overlay->dismiss(1);
        onStart(n - 1, lv, score, stack);
    });
    overlay->open();
    return overlay;
}

} // namespace plota
