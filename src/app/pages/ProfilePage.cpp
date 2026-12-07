#include "ProfilePage.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "games/Minesweeper.h"
#include "overlays/Dialogs.h"
#include "pages/MinesweeperPage.h"
#include "widgets/Controls.h"
#include "widgets/Effects.h"
#include "widgets/GameArt.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <QCoreApplication>

namespace plota {

namespace {

// Win / draw / loss proportion bar.
class WldBar : public QWidget {
public:
    WldBar(const GameStats& s, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_stats(s)
    {
        setFixedHeight(8);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0, 1, 0, -1);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 18));
        p.drawRoundedRect(r, 3, 3);
        const int total = m_stats.played();
        if (!total)
            return;
        qreal x = r.left();
        const struct {
            int n;
            QColor c;
        } parts[] = { { m_stats.wins, theme::kSuccess }, { m_stats.draws, theme::kWarning }, { m_stats.losses, theme::kDanger } };
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(r, 3, 3);
        p.setClipPath(clip);
        for (const auto& part : parts) {
            const qreal w = r.width() * part.n / total;
            p.setBrush(part.c);
            p.drawRect(QRectF(x, r.top(), w, r.height()));
            x += w;
        }
        p.restore();
    }

private:
    GameStats m_stats;
};

QFrame* gameStatCard(GameKind kind, const GameStats& s, const UserProfile* user)
{
    auto* card = makeCard();
    auto* l = new QHBoxLayout(card);
    l->setContentsMargins(12, 10, 14, 10);
    l->setSpacing(12);
    auto* art = new GameArtWidget(kind, card);
    art->setMinimumSize(64, 46);
    art->setFixedSize(64, 46);
    l->addWidget(art);
    auto* texts = new QVBoxLayout;
    texts->setSpacing(3);
    auto* top = new QHBoxLayout;
    top->addWidget(makeLabel(gameInfo(kind).name(), QStringLiteral("h3")), 1);
    QString ratingText = s.played() ? QString::number(s.rating) : QStringLiteral("-");
    if (!gameInfo(kind).isRated()) {
        // Solo game: show the best time of the hardest level that was cleared.
        ratingText = QStringLiteral("-");
        for (int level = kMinesweeperLevels - 1; user && level >= 0; --level) {
            const int best = user->bestTime(MinesweeperPage::recordKey(level));
            if (best > 0) {
                ratingText = QStringLiteral("\u23F1 ") + MinesweeperPage::formatTime(best);
                break;
            }
        }
    }
    auto* rating = makeLabel(ratingText, QStringLiteral("h3"));
    rating->setStyleSheet(QStringLiteral("color: %1;").arg(theme::gameColor(kind).lighter(140).name()));
    top->addWidget(rating);
    texts->addLayout(top);
    texts->addWidget(new WldBar(s, card));
    texts->addWidget(makeLabel(QCoreApplication::translate("plota::ProfilePage", "%1 W  -  %2 D  -  %3 L")
                                   .arg(s.wins)
                                   .arg(s.draws)
                                   .arg(s.losses),
                               QStringLiteral("muted")));
    l->addLayout(texts, 1);
    return card;
}

QString modeName(MatchMode mode)
{
    switch (mode) {
    case MatchMode::Ai: return QCoreApplication::translate("plota::ProfilePage", "vs AI");
    case MatchMode::Local: return QCoreApplication::translate("plota::ProfilePage", "Local");
    case MatchMode::Online: return QCoreApplication::translate("plota::ProfilePage", "Online");
    case MatchMode::Solo: return QCoreApplication::translate("plota::ProfilePage", "Solo");
    }
    return {};
}

QTableWidgetItem* cell(const QString& text, const QColor& color = QColor())
{
    auto* item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsEnabled);
    if (color.isValid())
        item->setForeground(color);
    return item;
}

void setupTable(QTableWidget* t, const QStringList& headers)
{
    t->setColumnCount(int(headers.size()));
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->hide();
    t->setShowGrid(false);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->setFocusPolicy(Qt::NoFocus);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    t->verticalHeader()->setDefaultSectionSize(42);
    t->setAlternatingRowColors(true);
}

} // namespace

// ---------------------------------------------------------------- ProfilePage

ProfilePage::ProfilePage(QWidget* parent)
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
    layout->setSpacing(18);

    auto* header = makeCard(content);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(24, 22, 24, 22);
    hl->setSpacing(20);
    m_avatar = new AvatarWidget(84, header);
    hl->addWidget(m_avatar);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_name = makeLabel(QString(), QStringLiteral("title"), header);
    m_username = makeLabel(QString(), QStringLiteral("dim"), header);
    m_since = makeLabel(QString(), QStringLiteral("muted"), header);
    titles->addWidget(m_name);
    titles->addWidget(m_username);
    titles->addWidget(m_since);
    hl->addLayout(titles, 1);
    auto* edit = makeButton(tr("Edit profile"), QString(), icons::Icon::Edit, true, header);
    hl->addWidget(edit, 0, Qt::AlignTop);
    layout->addWidget(header);

    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(12);
    for (const QString& caption : { tr("Games"), tr("Wins"), tr("Draws"), tr("Losses"), tr("Win rate"), tr("Points") }) {
        auto* tile = new StatTile(caption, content);
        m_tiles.append(tile);
        tiles->addWidget(tile);
    }
    layout->addLayout(tiles);

    layout->addWidget(makeLabel(tr("Ratings by game"), QStringLiteral("h2"), content));
    auto* gridHost = new QWidget(content);
    m_gameGrid = new QGridLayout(gridHost);
    m_gameGrid->setContentsMargins(0, 0, 0, 0);
    m_gameGrid->setSpacing(12);
    layout->addWidget(gridHost);

    layout->addWidget(makeLabel(tr("Match history"), QStringLiteral("h2"), content));
    auto* historyCard = makeCard(content);
    auto* hcl = new QVBoxLayout(historyCard);
    hcl->setContentsMargins(14, 10, 14, 12);
    m_history = new QTableWidget(historyCard);
    setupTable(m_history, { tr("Date"), tr("Game"), tr("Opponent"), tr("Mode"), tr("Result"), tr("Rating"), tr("Moves"), QString() });
    m_history->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_history->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_history->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Fixed);
    m_history->setColumnWidth(7, 120);
    m_history->setMinimumHeight(380);
    hcl->addWidget(m_history);
    m_emptyHistory = makeLabel(tr("No games yet. Your finished games will show up here, ready to replay."), QStringLiteral("muted"), historyCard);
    hcl->addWidget(m_emptyHistory);
    layout->addWidget(historyCard);
    layout->addStretch();

    connect(edit, &QPushButton::clicked, this, &ProfilePage::openEditor);
    connect(&app(), &AppContext::statsChanged, this, &ProfilePage::refresh);
}

void ProfilePage::refresh()
{
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    m_avatar->setPerson(user->displayName, QColor(user->avatarColor));
    m_name->setText(user->displayName);
    m_username->setText(QStringLiteral("@") + user->username);
    m_since->setText(tr("Member since %1").arg(QLocale().toString(user->created.date(), QLocale::LongFormat)));
    const GameStats t = user->totals();
    m_tiles[0]->setValue(QString::number(t.played()));
    m_tiles[1]->setValue(QString::number(t.wins), theme::kSuccess);
    m_tiles[2]->setValue(QString::number(t.draws), theme::kWarning);
    m_tiles[3]->setValue(QString::number(t.losses), theme::kDanger);
    m_tiles[4]->setValue(t.played() ? QStringLiteral("%1%").arg(qRound(100.0 * t.wins / t.played())) : QStringLiteral("-"));
    m_tiles[5]->setValue(QString::number(user->points()), theme::kAccent);

    while (QLayoutItem* item = m_gameGrid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    int i = 0;
    for (GameKind kind : allGames()) {
        const GameStats s = user->stats.value(QString::fromLatin1(gameInfo(kind).id));
        m_gameGrid->addWidget(gameStatCard(kind, s, user), i / 2, i % 2);
        ++i;
    }

    m_history->setRowCount(0);
    const auto& history = user->history;
    m_history->setRowCount(int(history.size()));
    for (int row = 0; row < history.size(); ++row) {
        const MatchRecord& r = history[row];
        const auto kind = gameKindFromId(r.game);
        QColor resultColor = r.result == QLatin1String("win") ? theme::kSuccess : r.result == QLatin1String("draw") ? theme::kWarning : theme::kDanger;
        const QString resultText = r.result == QLatin1String("win") ? tr("Win") : r.result == QLatin1String("draw") ? tr("Draw") : tr("Loss");
        m_history->setItem(row, 0, cell(QLocale().toString(r.date, QLocale::ShortFormat), theme::kTextDim));
        m_history->setItem(row, 1, cell(kind ? gameInfo(*kind).name() : r.game));
        QString opponent = r.opponent;
        if (kind == GameKind::Minesweeper) {
            for (int level = 0; level < kMinesweeperLevels; ++level)
                if (r.opponent == QLatin1String(minesweeperLevel(level).id))
                    opponent = MinesweeperPage::levelName(level);
        }
        m_history->setItem(row, 2, cell(opponent));
        m_history->setItem(row, 3, cell(modeName(r.mode), theme::kTextDim));
        m_history->setItem(row, 4, cell(resultText, resultColor));
        m_history->setItem(row, 5, cell(r.rated ? (r.ratingDelta >= 0 ? QStringLiteral("+%1") : QStringLiteral("%1")).arg(r.ratingDelta) : QStringLiteral("-"),
                                        r.ratingDelta > 0 ? theme::kSuccess : (r.ratingDelta < 0 ? theme::kDanger : theme::kTextDim)));
        m_history->setItem(row, 6, cell(QString::number(r.moves.size()), theme::kTextDim));
        if (kind && isBoardGame(*kind) && !r.moves.isEmpty()) {
            auto* replay = makeButton(tr("Replay"), QStringLiteral("chip"), icons::Icon::Play, true);
            connect(replay, &QPushButton::clicked, this, [this, r] { emit replayRequested(r); });
            auto* holder = new QWidget;
            auto* hl = new QHBoxLayout(holder);
            hl->setContentsMargins(4, 2, 4, 2);
            hl->addWidget(replay);
            m_history->setCellWidget(row, 7, holder);
        }
    }
    m_history->setVisible(!history.isEmpty());
    m_emptyHistory->setVisible(history.isEmpty());
}

void ProfilePage::openEditor()
{
    UserProfile* user = app().currentUser();
    if (!user)
        return;
    auto* overlay = new Overlay(window(), 520);
    auto* body = overlay->body();
    body->addWidget(makeLabel(tr("Edit profile"), QStringLiteral("h1")));
    auto* name = new QLineEdit(user->displayName);
    name->setMaxLength(40);
    auto* email = new QLineEdit(user->email);
    email->setPlaceholderText(tr("Email (optional)"));
    auto* phone = new QLineEdit(user->phone);
    phone->setPlaceholderText(tr("Phone number (optional)"));
    body->addWidget(makeLabel(tr("Display name"), QStringLiteral("muted")));
    body->addWidget(name);
    auto* contact = new QHBoxLayout;
    contact->addWidget(email);
    contact->addWidget(phone);
    body->addWidget(makeLabel(tr("Contact"), QStringLiteral("muted")));
    body->addLayout(contact);

    body->addWidget(makeLabel(tr("Avatar colour"), QStringLiteral("muted")));
    auto* swatches = new QHBoxLayout;
    auto selected = std::make_shared<QString>(user->avatarColor);
    QList<QPushButton*> buttons;
    for (const char* hex : { "#22d3ee", "#a78bfa", "#f472b6", "#34d399", "#fbbf24", "#60a5fa", "#fb7185", "#f97316" }) {
        auto* b = new QPushButton;
        b->setCheckable(true);
        b->setFixedSize(34, 34);
        b->setCursor(Qt::PointingHandCursor);
        const QString color = QString::fromLatin1(hex);
        b->setChecked(color.compare(user->avatarColor, Qt::CaseInsensitive) == 0);
        b->setStyleSheet(QStringLiteral("QPushButton { background: %1; border-radius: 17px; border: 2px solid transparent; padding: 0; }"
                                        "QPushButton:checked { border: 3px solid white; }")
                             .arg(color));
        swatches->addWidget(b);
        buttons << b;
        QObject::connect(b, &QPushButton::clicked, overlay, [selected, color] { *selected = color; });
    }
    for (QPushButton* b : buttons) {
        QObject::connect(b, &QPushButton::clicked, overlay, [b, buttons] {
            for (QPushButton* other : buttons)
                other->setChecked(other == b);
        });
    }
    swatches->addStretch();
    body->addLayout(swatches);

    body->addWidget(makeDivider());
    body->addWidget(makeLabel(tr("Change password (optional)"), QStringLiteral("muted")));
    auto* current = new QLineEdit;
    current->setEchoMode(QLineEdit::Password);
    current->setPlaceholderText(tr("Current password"));
    auto* next = new QLineEdit;
    next->setEchoMode(QLineEdit::Password);
    next->setPlaceholderText(tr("New password"));
    auto* confirm = new QLineEdit;
    confirm->setEchoMode(QLineEdit::Password);
    confirm->setPlaceholderText(tr("Confirm new password"));
    body->addWidget(current);
    auto* pwRow = new QHBoxLayout;
    pwRow->addWidget(next);
    pwRow->addWidget(confirm);
    body->addLayout(pwRow);
    auto* error = makeLabel(QString(), QStringLiteral("error"));
    error->setWordWrap(true);
    error->hide();
    body->addWidget(error);

    auto* row = new QHBoxLayout;
    auto* recovery = makeButton(tr("New recovery code"), QStringLiteral("ghost"));
    auto* cancel = makeButton(tr("Cancel"), QStringLiteral("ghost"));
    auto* save = makeButton(tr("Save changes"), QStringLiteral("primary"));
    row->addWidget(recovery);
    row->addStretch();
    row->addWidget(cancel);
    row->addWidget(save);
    body->addLayout(row);

    QObject::connect(cancel, &QPushButton::clicked, overlay, [overlay] { overlay->dismiss(0); });
    QObject::connect(recovery, &QPushButton::clicked, overlay, [this, overlay, user] {
        const QString code = app().users().regenerateRecoveryCode(*user);
        app().users().save();
        overlay->dismiss(0);
        showRecoveryCode(window(), code);
    });
    QObject::connect(save, &QPushButton::clicked, overlay, [this, overlay, user, name, email, phone, current, next, confirm, error, selected] {
        auto fail = [error](const QString& text) {
            error->setText(text);
            error->show();
            app().play(Sfx::Error);
        };
        if (!email->text().trimmed().isEmpty() && !UserStore::isValidEmail(email->text().trimmed()))
            return fail(tr("Please enter a valid email address."));
        if (!phone->text().trimmed().isEmpty() && !UserStore::isValidPhone(phone->text().trimmed()))
            return fail(tr("Please enter a valid phone number (10-14 digits)."));
        if (!next->text().isEmpty() || !current->text().isEmpty()) {
            if (next->text() != confirm->text())
                return fail(tr("The new passwords do not match."));
            QString err;
            if (!app().users().changePassword(*user, current->text(), next->text(), &err))
                return fail(err);
        }
        user->displayName = name->text().trimmed().isEmpty() ? user->username : name->text().trimmed();
        user->email = email->text().trimmed();
        user->phone = phone->text().trimmed();
        user->avatarColor = *selected;
        app().users().save();
        overlay->dismiss(1);
        app().notifyStatsChanged();
        emit app().userChanged();
        Toast::show(window(), tr("Profile updated"), Toast::Success);
    });
    overlay->open();
}

// ------------------------------------------------------------- LeaderboardPage

LeaderboardPage::LeaderboardPage(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(36, 30, 36, 30);
    layout->setSpacing(16);
    auto* header = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    titles->addWidget(makeLabel(tr("Leaderboard"), QStringLiteral("title")));
    titles->addWidget(makeLabel(tr("Everyone who plays Plota on this computer, ranked."), QStringLiteral("dim")));
    header->addLayout(titles, 1);
    m_filter = new QComboBox;
    m_filter->setMinimumWidth(200);
    m_filter->addItem(tr("All games"), -1);
    for (GameKind kind : allGames())
        m_filter->addItem(gameInfo(kind).name(), int(kind));
    header->addWidget(m_filter, 0, Qt::AlignBottom);
    layout->addLayout(header);

    auto* card = makeCard();
    auto* cl = new QVBoxLayout(card);
    cl->setContentsMargins(14, 10, 14, 12);
    m_table = new QTableWidget(card);
    setupTable(m_table, { tr("Rank"), tr("Player"), tr("Rating"), tr("Played"), tr("Wins"), tr("Draws"), tr("Losses"), tr("Win %"), tr("Points") });
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setIconSize(QSize(30, 30));
    m_table->verticalHeader()->setDefaultSectionSize(50);
    cl->addWidget(m_table);
    layout->addWidget(card, 1);
    m_hint = makeLabel(tr("Points: 3 per win and 1 per draw against the AI or online. Ratings use the Elo system."),
                       QStringLiteral("muted"));
    layout->addWidget(m_hint);
    connect(m_filter, &QComboBox::currentIndexChanged, this, &LeaderboardPage::refresh);
    connect(&app(), &AppContext::statsChanged, this, &LeaderboardPage::refresh);
}

void LeaderboardPage::refresh()
{
    const int filter = m_filter->currentData().toInt();
    struct Row {
        const UserProfile* user;
        GameStats stats;
        int points;
    };
    QList<Row> rows;
    for (const auto& u : app().users().users()) {
        Row r { u.get(), {}, 0 };
        if (filter < 0) {
            r.stats = u->totals();
            r.points = u->points();
        } else {
            r.stats = u->stats.value(QString::fromLatin1(gameInfo(GameKind(filter)).id));
            r.points = r.stats.wins * 3 + r.stats.draws;
        }
        rows.append(r);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.points != b.points)
            return a.points > b.points;
        return a.stats.rating > b.stats.rating;
    });
    m_table->setRowCount(int(rows.size()));
    const UserProfile* me = app().currentUser();
    for (int i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const bool isMe = r.user == me;
        QPixmap medal(30, 30);
        medal.fill(Qt::transparent);
        {
            QPainter p(&medal);
            p.setRenderHint(QPainter::Antialiasing);
            const QColor colors[3] = { QColor(0xFB, 0xBF, 0x24), QColor(0xCB, 0xD5, 0xE1), QColor(0xD9, 0x77, 0x06) };
            p.setPen(Qt::NoPen);
            p.setBrush(i < 3 ? colors[i] : QColor(255, 255, 255, 20));
            p.drawEllipse(QRectF(2, 2, 26, 26));
            p.setPen(i < 3 ? QColor(0x1E, 0x29, 0x3B) : theme::kTextDim);
            p.setFont(theme::font(9.5, QFont::Black));
            p.drawText(QRectF(0, 0, 30, 30), Qt::AlignCenter, QString::number(i + 1));
        }
        auto* rank = new QTableWidgetItem(QIcon(medal), QString());
        rank->setFlags(Qt::ItemIsEnabled);
        m_table->setItem(i, 0, rank);
        QPixmap av(30, 30);
        av.fill(Qt::transparent);
        {
            QPainter p(&av);
            paintAvatar(p, QRectF(1, 1, 28, 28), r.user->displayName, QColor(r.user->avatarColor));
        }
        auto* player = new QTableWidgetItem(QIcon(av), isMe ? tr("%1 (you)").arg(r.user->displayName) : r.user->displayName);
        player->setFlags(Qt::ItemIsEnabled);
        if (isMe) {
            QFont f = player->font();
            f.setBold(true);
            player->setFont(f);
            player->setForeground(theme::kAccent);
        }
        m_table->setItem(i, 1, player);
        const int played = r.stats.played();
        const bool unrated = filter >= 0 && !gameInfo(GameKind(filter)).isRated();
        m_table->setItem(i, 2, cell(played && !unrated ? QString::number(filter < 0 ? r.user->overallRating() : r.stats.rating) : QStringLiteral("-")));
        m_table->setItem(i, 3, cell(QString::number(played), theme::kTextDim));
        m_table->setItem(i, 4, cell(QString::number(r.stats.wins), theme::kSuccess));
        m_table->setItem(i, 5, cell(QString::number(r.stats.draws), theme::kWarning));
        m_table->setItem(i, 6, cell(QString::number(r.stats.losses), theme::kDanger));
        m_table->setItem(i, 7, cell(played ? QStringLiteral("%1%").arg(qRound(100.0 * r.stats.wins / played)) : QStringLiteral("-")));
        auto* pts = cell(QString::number(r.points), theme::kAccent);
        QFont f = pts->font();
        f.setBold(true);
        pts->setFont(f);
        m_table->setItem(i, 8, pts);
    }
}

} // namespace plota
