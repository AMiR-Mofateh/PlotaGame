#include "MinesweeperPanel.h"

#include "AppContext.h"
#include "Icons.h"
#include "Theme.h"
#include "game/MinesweeperProgress.h"
#include "game/MinesweeperSkin.h"
#include "games/MinesweeperStages.h"
#include "pages/MinesweeperPage.h"
#include "widgets/Controls.h"
#include "widgets/TileGrid.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

namespace plota {

namespace {

constexpr int kLevelCount = kMinesweeperLevels + 1; // the last one is the custom size
const QColor kGold(0xFB, 0xBF, 0x24);

QWidget* switchRow(ToggleSwitch* toggle, const QString& title, const QString& detail, QWidget* parent)
{
    auto* w = new QWidget(parent);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);
    auto* texts = new QVBoxLayout;
    texts->setSpacing(0);
    texts->addWidget(makeLabel(title, QString(), w));
    auto* d = makeLabel(detail, QStringLiteral("muted"), w);
    d->setWordWrap(true);
    texts->addWidget(d);
    l->addLayout(texts, 1);
    l->addWidget(toggle, 0, Qt::AlignVCenter);
    return w;
}

void paintStars(QPainter& p, const QPointF& centre, qreal size, int stars, bool dim)
{
    for (int i = 0; i < 3; ++i) {
        const QRectF r(centre.x() + (i - 1) * size * 1.12 - size / 2, centre.y() - size / 2, size, size);
        icons::paint(p, icons::Icon::Star, r, i < stars ? kGold : QColor(255, 255, 255, dim ? 16 : 42));
    }
}

QString starLine(int stars)
{
    return QString(stars, QChar(0x2605)) + QString(3 - stars, QChar(0x2606));
}

} // namespace

MinesweeperPanel::MinesweeperPanel(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("Card"));
    setFixedWidth(330);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    // Small windows scroll the panel instead of squeezing it.
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    outer->addWidget(scroll);
    auto* content = new QWidget;
    scroll->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 16);
    layout->setSpacing(12);

    m_tabs = new SegmentedControl(content);
    m_tabs->addOption(tr("Classic"));
    m_tabs->addOption(tr("Stages"));
    m_tabs->addOption(tr("Daily"));
    layout->addWidget(m_tabs);
    m_pages = { buildClassic(), buildStages(), buildDaily() };
    for (QWidget* page : m_pages)
        layout->addWidget(page);
    showPage(Classic);
    layout->addStretch();
    layout->addWidget(makeDivider(content));
    m_quickSwitch = new ToggleSwitch(content);
    layout->addWidget(switchRow(m_quickSwitch, tr("Quick flags"), tr("Click a number to flag its obvious mines"), content));
    m_flagSwitch = new ToggleSwitch(content);
    layout->addWidget(switchRow(m_flagSwitch, tr("Flag mode (F)"), tr("Clicks place flags - handy on touchpads"), content));

    connect(m_tabs, &SegmentedControl::currentIndexChanged, this, [this](int index) {
        showPage(index);
        emit tabChosen(index);
    });
    connect(m_flagSwitch, &QAbstractButton::toggled, this, &MinesweeperPanel::flagModeChanged);
    connect(m_quickSwitch, &QAbstractButton::toggled, this, &MinesweeperPanel::quickFlagsChanged);
}

QWidget* MinesweeperPanel::buildClassic()
{
    auto* page = new QWidget;
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);

    m_levels = new TileGrid(1, 36, 5, page);
    m_levels->setCount(kLevelCount);
    m_levels->setPainter([this](QPainter& p, const TileGrid::Tile& tile) {
        TileGrid::paintBase(p, tile, theme::kAccent, 10);
        const bool custom = tile.index == kMinesweeperLevels;
        const UserProfile* user = app().currentUser();
        const int best = custom || !user ? 0 : user->bestTime(MinesweeperPage::recordKey(tile.index, m_type->currentIndex()));
        const QRectF r = tile.rect.adjusted(12, 0, -12, 0);
        const Qt::Alignment lead = Qt::AlignLeading; // the painter mirrors these in right-to-left layouts
        const Qt::Alignment trail = Qt::AlignTrailing;
        p.setFont(theme::font(10, tile.current ? QFont::Bold : QFont::DemiBold));
        p.setPen(tile.current ? theme::kText : QColor(0xC3, 0xCC, 0xDD));
        const QString name = MinesweeperPage::levelName(tile.index);
        p.drawText(r, int(lead | Qt::AlignVCenter), name);
        const qreal used = p.fontMetrics().horizontalAdvance(name) + 10;
        p.setFont(theme::font(8.5));
        p.setPen(theme::kTextMuted);
        const QString size = custom ? tr("your own size") : QStringLiteral("\u200E%1\u00D7%2 \u00B7 %3\u200E")
                                                                .arg(minesweeperLevel(tile.index).cols)
                                                                .arg(minesweeperLevel(tile.index).rows)
                                                                .arg(minesweeperLevel(tile.index).mines);
        p.drawText(isRightToLeft() ? r.adjusted(0, 0, -used, 0) : r.adjusted(used, 0, 0, 0), int(lead | Qt::AlignVCenter), size);
        if (best > 0) {
            p.setFont(theme::font(9.5, QFont::Bold));
            p.setPen(theme::kSuccess);
            p.drawText(r, int(trail | Qt::AlignVCenter), MinesweeperPage::formatTime(best));
        }
    });
    m_levels->setToolTips([](int index) {
        if (index == kMinesweeperLevels)
            return tr("Choose the size and the number of mines yourself");
        const MinesweeperLevel& level = minesweeperLevel(index);
        return tr("%1 \u00D7 %2 tiles, %3 mines").arg(level.cols).arg(level.rows).arg(level.mines);
    });
    l->addWidget(m_levels);

    l->addWidget(makeLabel(tr("Kind of field"), QStringLiteral("muted"), page));
    m_type = new SegmentedControl(page);
    m_type->addOption(tr("Luck"));
    m_type->addOption(tr("Fair"));
    m_type->addOption(tr("Tricky"));
    m_type->addOption(tr("Fiendish"));
    l->addWidget(m_type);
    m_typeInfo = makeLabel(QString(), QStringLiteral("muted"), page);
    m_typeInfo->setWordWrap(true);
    m_typeInfo->setMinimumHeight(34);
    m_typeInfo->setAlignment(Qt::AlignTop | Qt::AlignLeading);
    l->addWidget(m_typeInfo);

    m_skins = new TileGrid(kMinesweeperSkins, 34, 6, page);
    m_skins->setCount(kMinesweeperSkins);
    m_skins->setPainter([](QPainter& p, const TileGrid::Tile& tile) {
        paintSkinPreview(p, tile.rect.adjusted(1.5, 1.5, -1.5, -1.5), tile.index);
        if (tile.current || tile.hovered) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(tile.current ? theme::kAccent : QColor(255, 255, 255, 90), tile.current ? 2 : 1));
            p.drawRoundedRect(tile.rect.adjusted(1, 1, -1, -1), 8, 8);
        }
    });
    m_skins->setToolTips([](int index) { return minesweeperSkinName(index); });
    l->addWidget(m_skins);

    m_recordsTitle = makeLabel(QString(), QStringLiteral("h3"), page);
    l->addWidget(m_recordsTitle);
    m_records = new QWidget(page);
    auto* grid = new QGridLayout(m_records);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(1, 1);
    l->addWidget(m_records);
    m_totals = makeLabel(QString(), QStringLiteral("muted"), page);
    l->addWidget(m_totals);
    l->addStretch();

    connect(m_levels, &TileGrid::chosen, this, &MinesweeperPanel::levelChosen);
    connect(m_type, &SegmentedControl::currentIndexChanged, this, [this](int index) {
        setFieldType(index);
        emit fieldTypeChosen(index);
    });
    connect(m_skins, &TileGrid::chosen, this, &MinesweeperPanel::skinChosen);
    return page;
}

QWidget* MinesweeperPanel::buildStages()
{
    auto* page = new QWidget;
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);

    auto* head = new QHBoxLayout;
    head->setSpacing(6);
    m_prevChapter = makeIconButton(isRightToLeft() ? icons::Icon::Next : icons::Icon::Prev, tr("Previous chapter"), page);
    m_nextChapter = makeIconButton(isRightToLeft() ? icons::Icon::Prev : icons::Icon::Next, tr("Next chapter"), page);
    for (QPushButton* b : { m_prevChapter, m_nextChapter }) {
        b->setFixedSize(38, 38);
        b->setIconSize(QSize(14, 14));
    }
    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    m_chapterTitle = makeLabel(QString(), QStringLiteral("h3"), page);
    m_chapterTitle->setAlignment(Qt::AlignCenter);
    m_chapterStars = makeLabel(QString(), QStringLiteral("muted"), page);
    m_chapterStars->setAlignment(Qt::AlignCenter);
    titles->addWidget(m_chapterTitle);
    titles->addWidget(m_chapterStars);
    head->addWidget(m_prevChapter);
    head->addLayout(titles, 1);
    head->addWidget(m_nextChapter);
    l->addLayout(head);

    m_stages = new TileGrid(5, 56, 7, page);
    m_stages->setCount(kStagesPerChapter);
    m_stages->setEnabledTest([this](int index) {
        return mineprogress::isUnlocked(app().currentUser(), m_chapter * kStagesPerChapter + index + 1);
    });
    m_stages->setPainter([this](QPainter& p, const TileGrid::Tile& tile) {
        const int number = m_chapter * kStagesPerChapter + tile.index + 1;
        const int stars = mineprogress::stageStars(app().currentUser(), number);
        const MinesweeperSkin& skin = minesweeperSkin(mineprogress::chapterSkin(m_chapter));
        // Cleared stages are open ground in the colours of the chapter, the others still tiles.
        const QRectF r = tile.rect.adjusted(1.5, 1.5, -1.5, -1.5);
        if (!tile.enabled) {
            TileGrid::paintBase(p, tile, theme::kAccent);
            icons::paint(p, icons::Icon::Lock, QRectF(r.center().x() - 9, r.center().y() - 9, 18, 18), QColor(255, 255, 255, 60));
            return;
        }
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, stars > 0 ? theme::mix(skin.tileTop[0], skin.panel, 0.55) : skin.tileTop[0]);
        g.setColorAt(1, stars > 0 ? theme::mix(skin.tileBottom[0], skin.panel, 0.6) : skin.tileBottom[0]);
        p.setBrush(g);
        p.setPen(QPen(tile.current ? QColor(Qt::white) : (tile.hovered ? QColor(255, 255, 255, 150) : QColor(255, 255, 255, 40)), tile.current ? 2.2 : 1));
        p.drawRoundedRect(r, 10, 10);
        const bool darkText = !tile.current && stars == 0 && qGray(skin.tileTop[0].rgb()) > 150;
        p.setPen(darkText ? QColor(0x1F, 0x2A, 0x37) : QColor(255, 255, 255));
        p.setFont(theme::font(13, QFont::Black));
        p.drawText(QRectF(r.left(), r.top() + 4, r.width(), 28), Qt::AlignCenter, QString::number(number));
        paintStars(p, QPointF(r.center().x(), r.bottom() - 13), 10.5, stars, false);
    });
    m_stages->setToolTips([this](int index) {
        const int number = m_chapter * kStagesPerChapter + index + 1;
        if (!mineprogress::isUnlocked(app().currentUser(), number))
            return tr("Clear an earlier stage first");
        const MinesweeperStage stage = minesweeperStage(number);
        return tr("%1 \u00D7 %2 tiles, %3 mines").arg(stage.setup.cols).arg(stage.setup.rows).arg(stage.setup.mines);
    });
    l->addWidget(m_stages);

    auto* card = makeCard(page);
    auto* cl = new QVBoxLayout(card);
    cl->setContentsMargins(14, 12, 14, 12);
    cl->setSpacing(4);
    m_stageTitle = makeLabel(QString(), QStringLiteral("h3"), card);
    m_stageGoals = makeLabel(QString(), QStringLiteral("dim"), card);
    m_stageGoals->setWordWrap(true);
    cl->addWidget(m_stageTitle);
    cl->addWidget(m_stageGoals);
    l->addWidget(card);
    m_stageTotal = makeLabel(QString(), QStringLiteral("muted"), page);
    m_stageTotal->setWordWrap(true);
    l->addWidget(m_stageTotal);
    l->addStretch();

    connect(m_prevChapter, &QPushButton::clicked, this, [this] { showChapter(m_chapter - 1); });
    connect(m_nextChapter, &QPushButton::clicked, this, [this] { showChapter(m_chapter + 1); });
    connect(m_stages, &TileGrid::chosen, this, [this](int index) { emit stageChosen(m_chapter * kStagesPerChapter + index + 1); });
    return page;
}

QWidget* MinesweeperPanel::buildDaily()
{
    auto* page = new QWidget;
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);

    m_dayTitle = makeLabel(QString(), QStringLiteral("h2"), page);
    m_dayTitle->setWordWrap(true);
    l->addWidget(m_dayTitle);
    m_days = new TileGrid(mineprogress::kOpenDays, 64, 5, page);
    m_days->setCount(mineprogress::kOpenDays);
    m_days->setPainter([this](QPainter& p, const TileGrid::Tile& tile) {
        TileGrid::paintBase(p, tile, theme::kWarning, 10);
        const qint64 day = dayAt(tile.index);
        const int stars = mineprogress::dailyStars(app().currentUser(), day);
        const bool today = day == mineprogress::today();
        const QRectF r = tile.rect;
        p.setFont(theme::font(8));
        p.setPen(today ? theme::kWarning : theme::kTextMuted);
        p.drawText(QRectF(r.left(), r.top() + 5, r.width(), 16), Qt::AlignCenter, mineprogress::shortWeekday(day));
        p.setFont(theme::font(11.5, QFont::Bold));
        p.setPen(theme::kText);
        p.drawText(QRectF(r.left(), r.top() + 20, r.width(), 20), Qt::AlignCenter, mineprogress::dayOfMonth(day));
        if (stars > 0)
            paintStars(p, QPointF(r.center().x(), r.bottom() - 13), 9, stars, false);
        else {
            p.setPen(Qt::NoPen);
            p.setBrush(today ? theme::kWarning : QColor(255, 255, 255, 40));
            p.drawEllipse(QPointF(r.center().x(), r.bottom() - 13), 2.6, 2.6);
        }
    });
    m_days->setToolTips([this](int index) { return mineprogress::dayName(dayAt(index), true); });
    l->addWidget(m_days);
    auto* card = makeCard(page);
    auto* cl = new QVBoxLayout(card);
    cl->setContentsMargins(14, 12, 14, 12);
    cl->setSpacing(6);
    m_dayInfo = makeLabel(QString(), QStringLiteral("dim"), card);
    m_dayInfo->setWordWrap(true);
    cl->addWidget(m_dayInfo);
    l->addWidget(card);
    m_streak = makeLabel(QString(), QStringLiteral("h3"), page);
    m_streak->setWordWrap(true);
    l->addWidget(m_streak);
    auto* note = makeLabel(tr("Everybody gets the same field, and it grows harder towards the end of the week. "
                              "A missed day stays open for a week."),
                           QStringLiteral("muted"), page);
    note->setWordWrap(true);
    l->addWidget(note);
    l->addStretch();
    connect(m_days, &TileGrid::chosen, this, [this](int index) { emit dayChosen(dayAt(index)); });
    return page;
}

qint64 MinesweeperPanel::dayAt(int index) const
{
    return mineprogress::today() - (mineprogress::kOpenDays - 1) + index;
}

int MinesweeperPanel::tab() const
{
    return m_tabs->currentIndex();
}

void MinesweeperPanel::setTab(int tab)
{
    const QSignalBlocker block(m_tabs);
    m_tabs->setCurrentIndex(tab);
    showPage(tab);
}

void MinesweeperPanel::showPage(int tab)
{
    for (int i = 0; i < int(m_pages.size()); ++i)
        m_pages[size_t(i)]->setVisible(i == tab);
}

void MinesweeperPanel::setLevel(int level)
{
    m_levels->setCurrent(level);
    refreshRecords();
}

void MinesweeperPanel::setFieldType(int type)
{
    {
        const QSignalBlocker block(m_type);
        m_type->setCurrentIndex(type);
    }
    switch (type) {
    case MinesweeperPage::Random: m_typeInfo->setText(tr("Mines anywhere, as in the old days. Sometimes you have to guess.")); break;
    case MinesweeperPage::Fair: m_typeInfo->setText(tr("Every field can be cleared by logic alone.")); break;
    case MinesweeperPage::Tricky: m_typeInfo->setText(tr("Also free of guessing, but now and then several numbers have to be combined.")); break;
    default: m_typeInfo->setText(tr("Long chains of reasoning, again and again. Still no guessing.")); break;
    }
    m_levels->update();
    refreshRecords();
}

void MinesweeperPanel::setStage(int stage)
{
    m_stage = stage;
    if (stage > 0)
        showChapter((stage - 1) / kStagesPerChapter);
    else
        showChapter(m_chapter);
}

void MinesweeperPanel::setDay(qint64 day)
{
    m_day = day;
    const qint64 index = day - dayAt(0);
    m_days->setCurrent(day > 0 && index >= 0 && index < mineprogress::kOpenDays ? int(index) : -1);
    refreshDailyInfo();
}

void MinesweeperPanel::setSkin(int skin)
{
    m_skins->setCurrent(skin);
}

void MinesweeperPanel::setFlagMode(bool on)
{
    const QSignalBlocker block(m_flagSwitch);
    m_flagSwitch->setChecked(on);
    m_flagSwitch->update();
}

void MinesweeperPanel::setQuickFlags(bool on)
{
    const QSignalBlocker block(m_quickSwitch);
    m_quickSwitch->setChecked(on);
    m_quickSwitch->update();
}

void MinesweeperPanel::showChapter(int chapter)
{
    m_chapter = std::clamp(chapter, 0, kMinesweeperChapters - 1);
    const int first = m_chapter * kStagesPerChapter + 1;
    m_stages->setCurrent(m_stage >= first && m_stage < first + kStagesPerChapter ? m_stage - first : -1);
    m_chapterTitle->setText(tr("Chapter %1 \u00B7 %2").arg(m_chapter + 1).arg(mineprogress::chapterName(m_chapter)));
    int stars = 0;
    for (int i = 0; i < kStagesPerChapter; ++i)
        stars += mineprogress::stageStars(app().currentUser(), first + i);
    m_chapterStars->setText(QStringLiteral("\u2605 %1 / %2").arg(stars).arg(3 * kStagesPerChapter));
    m_prevChapter->setEnabled(m_chapter > 0);
    m_nextChapter->setEnabled(m_chapter + 1 < kMinesweeperChapters);
    m_stages->update();
    refreshStageInfo();
}

void MinesweeperPanel::refreshStageInfo()
{
    const UserProfile* user = app().currentUser();
    const int number = m_stage > 0 ? m_stage : mineprogress::nextStage(user);
    const MinesweeperStage stage = minesweeperStage(number);
    const int stars = mineprogress::stageStars(user, number);
    m_stageTitle->setText(tr("Stage %1  %2").arg(number).arg(starLine(stars)));
    QString text = tr("%1 \u00D7 %2, %3 mines, %4 lives").arg(stage.setup.cols).arg(stage.setup.rows).arg(stage.setup.mines).arg(stage.setup.lives);
    text += QLatin1Char('\n') + tr("\u2605 clear the field");
    text += QLatin1Char('\n') + tr("\u2605 without stepping on a mine");
    text += QLatin1Char('\n') + tr("\u2605 in %1 or less").arg(MinesweeperPage::formatTime(stage.parSeconds * 1000, false));
    const int best = user ? user->bestTime(mineprogress::stageTimeKey(number)) : 0;
    if (best > 0)
        text += QLatin1Char('\n') + tr("Your best time: %1").arg(MinesweeperPage::formatTime(best));
    m_stageGoals->setText(text);
    const int total = mineprogress::totalStars(user);
    m_stageTotal->setText(total == 3 * kMinesweeperStages ? tr("All %1 stars collected. Respect!").arg(total)
                                                           : tr("%1 of %2 stages cleared, %3 of %4 stars. Two hard stages may be skipped.")
                                                                 .arg(mineprogress::clearedStages(user))
                                                                 .arg(kMinesweeperStages)
                                                                 .arg(total)
                                                                 .arg(3 * kMinesweeperStages));
}

void MinesweeperPanel::refreshDailyInfo()
{
    const UserProfile* user = app().currentUser();
    const qint64 today = mineprogress::today();
    const qint64 day = m_day > 0 ? m_day : today;
    const MinesweeperStage stage = minesweeperDaily(day, mineprogress::weekday(day));
    m_dayTitle->setText(mineprogress::dayName(day, true));
    static const char* const kLogic[3] = { QT_TR_NOOP("clear logic"), QT_TR_NOOP("tricky logic"), QT_TR_NOOP("fiendish logic") };
    QString text = tr("%1 \u00D7 %2, %3 mines, %4").arg(stage.setup.cols).arg(stage.setup.rows).arg(stage.setup.mines).arg(tr(kLogic[int(stage.setup.logic)]));
    text += QLatin1Char('\n') + tr("Time to beat: %1").arg(MinesweeperPage::formatTime(stage.parSeconds * 1000, false));
    const int stars = mineprogress::dailyStars(user, day);
    const int best = user ? user->bestTime(mineprogress::dailyTimeKey(day)) : 0;
    if (stars > 0)
        text += QLatin1Char('\n') + (best > 0 ? tr("Cleared %1 in %2").arg(starLine(stars), MinesweeperPage::formatTime(best))
                                              : tr("Cleared %1").arg(starLine(stars)));
    m_dayInfo->setText(text);
    const int streak = mineprogress::dailyStreak(user, today);
    const bool open = mineprogress::dailyStars(user, today) == 0;
    if (streak == 0)
        m_streak->setText(tr("Clear today's field to start a streak."));
    else if (open)
        m_streak->setText(tr("Daily streak: %1 - today is still open!").arg(streak));
    else
        m_streak->setText(tr("Daily streak: %1. See you tomorrow!").arg(streak));
    m_streak->setStyleSheet(QStringLiteral("color: %1;").arg((streak > 0 ? kGold : theme::kTextDim).name()));
    m_days->update();
}

void MinesweeperPanel::refreshRecords()
{
    if (!m_records)
        return;
    const int level = m_levels->current();
    const int type = m_type->currentIndex();
    auto* grid = static_cast<QGridLayout*>(m_records->layout());
    while (QLayoutItem* item = grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const UserProfile* user = app().currentUser();
    if (level < 0 || level >= kMinesweeperLevels) {
        m_recordsTitle->setText(tr("Local records"));
        grid->addWidget(makeLabel(tr("Your own sizes are not ranked."), QStringLiteral("muted"), m_records), 0, 0, 1, 3);
    } else {
        m_recordsTitle->setText(tr("Local records - %1").arg(MinesweeperPage::levelName(level)));
        struct Entry {
            QString name;
            int ms;
            bool me;
        };
        QList<Entry> entries;
        for (const auto& u : app().users().users()) {
            const int best = u->bestTime(MinesweeperPage::recordKey(level, type));
            if (best > 0)
                entries.append({ u->displayName, best, u.get() == user });
        }
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.ms < b.ms; });
        if (entries.isEmpty())
            grid->addWidget(makeLabel(tr("No records yet - be the first!"), QStringLiteral("muted"), m_records), 0, 0, 1, 3);
        for (int i = 0; i < std::min<int>(3, int(entries.size())); ++i) {
            const Entry& e = entries[i];
            const QString color = QStringLiteral("color: %1;").arg(e.me ? theme::kAccent.name() : theme::kText.name());
            auto* name = makeLabel(e.name, QString(), m_records);
            name->setStyleSheet(color);
            auto* time = makeLabel(MinesweeperPage::formatTime(e.ms), QString(), m_records);
            time->setFont(theme::font(10, QFont::Bold));
            time->setStyleSheet(color);
            grid->addWidget(makeLabel(QStringLiteral("%1.").arg(i + 1), QStringLiteral("muted"), m_records), i, 0);
            grid->addWidget(name, i, 1);
            grid->addWidget(time, i, 2, Qt::AlignTrailing);
        }
    }
    const GameStats s = user ? user->stats.value(QStringLiteral("minesweeper")) : GameStats();
    m_totals->setText(s.played() ? tr("%1 fields played, %2 cleared (%3%)").arg(s.played()).arg(s.wins).arg(qRound(100.0 * s.wins / s.played()))
                                 : QString());
}

void MinesweeperPanel::refresh()
{
    m_levels->update();
    refreshRecords();
    showChapter(m_chapter);
    refreshDailyInfo();
}

} // namespace plota
