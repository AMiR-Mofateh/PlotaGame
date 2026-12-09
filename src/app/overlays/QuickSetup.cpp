#include "QuickSetup.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Theme.h"
#include "games/Minesweeper.h"
#include "overlays/Dialogs.h"
#include "widgets/CardThemePicker.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/GameArt.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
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

Overlay* openMinesweeperSetup(QWidget* host, std::function<void(int level, bool noGuess)> onStart)
{
    auto* overlay = makeDialog(host, GameKind::Minesweeper);
    auto* layout = overlay->body();
    auto* level = new SegmentedControl;
    level->addOption(QuickSetup::tr("Beginner"), 0);
    level->addOption(QuickSetup::tr("Intermediate"), 1);
    level->addOption(QuickSetup::tr("Expert"), 2);
    level->setCurrentIndex(std::clamp(app().value(QStringLiteral("minesweeper/level"), 0).toInt(), 0, kMinesweeperLevels - 1));
    layout->addWidget(captioned(QuickSetup::tr("Difficulty"), level));
    auto* size = makeLabel(QString(), QStringLiteral("muted"));
    auto updateSize = [size, level] {
        const MinesweeperLevel& L = minesweeperLevel(level->currentIndex());
        size->setText(QuickSetup::tr("%1 \u00D7 %2 field with %3 mines").arg(L.cols).arg(L.rows).arg(L.mines));
    };
    updateSize();
    QObject::connect(level, &SegmentedControl::currentIndexChanged, overlay, updateSize);
    layout->addWidget(size);

    auto* row = new QHBoxLayout;
    auto* texts = new QVBoxLayout;
    texts->setSpacing(0);
    texts->addWidget(makeLabel(QuickSetup::tr("No guessing")));
    auto* detail = makeLabel(QuickSetup::tr("Generate only boards that can be cleared by logic alone"), QStringLiteral("muted"));
    detail->setWordWrap(true);
    texts->addWidget(detail);
    row->addLayout(texts, 1);
    auto* noGuess = new ToggleSwitch;
    noGuess->setChecked(app().value(QStringLiteral("minesweeper/noGuess"), true).toBool());
    row->addWidget(noGuess, 0, Qt::AlignVCenter);
    layout->addLayout(row);
    layout->addSpacing(6);

    QPushButton* start = nullptr;
    layout->addLayout(buttonRow(overlay, &start));
    QObject::connect(start, &QPushButton::clicked, overlay, [overlay, level, noGuess, onStart] {
        const int lv = level->currentIndex();
        const bool ng = noGuess->isChecked();
        overlay->dismiss(1);
        onStart(lv, ng);
    });
    overlay->open();
    return overlay;
}

Overlay* openSpadesSetup(QWidget* host, std::function<void(int level, int targetScore)> onStart)
{
    auto* overlay = makeDialog(host, GameKind::Spades);
    auto* layout = overlay->body();
    auto* level = new SegmentedControl;
    for (int i = 0; i < kAiLevels; ++i)
        level->addOption(aiLevelName(i), i);
    level->setCurrentIndex(std::clamp(app().value(QStringLiteral("spades/level"), 1).toInt(), 0, kAiLevels - 1));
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
        const int lv = level->currentData().toInt();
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
    auto* level = new SegmentedControl;
    for (int i = 0; i < kAiLevels; ++i)
        level->addOption(aiLevelName(i), i);
    level->setCurrentIndex(std::clamp(app().value(QStringLiteral("uno/level"), 1).toInt(), 0, kAiLevels - 1));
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
        const int lv = level->currentData().toInt();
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
