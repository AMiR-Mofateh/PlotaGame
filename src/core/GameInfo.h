#pragma once

#include "GameTypes.h"

#include <QString>
#include <QStringList>

#include <array>
#include <optional>

namespace plota {

// Static metadata about each game (names, rules, side names), all translatable.
struct GameInfo {
    GameKind kind;
    const char* id;    // stable identifier used in saves and the network protocol
    int typicalMinutes;
    int players;       // 1 (solo puzzle), 2 (board games), 4 (Spades) or 8 (UNO: two to eight)

    bool isBoardGame() const { return players == 2; }
    // Elo only makes sense for two sides; solo and free-for-all games keep plain statistics.
    bool isRated() const { return players == 2 || players == 4; }

    QString name() const;
    QString tagline() const;
    QString rules() const;
    QStringList tips() const; // short pieces of strategy, shown next to the board
    QString sideName(int side) const;
};

const GameInfo& gameInfo(GameKind kind);
const std::array<GameKind, kGameCount>& allGames();        // the whole library in display order
const std::array<GameKind, kBoardGameCount>& boardGames(); // two-player games (online play, replays)
bool isBoardGame(GameKind kind);
bool isRatedGame(const QString& id);
std::optional<GameKind> gameKindFromId(const QString& id);

QString describeEndReason(const QString& reason);
QString aiLevelName(int level);
int aiRating(int level);
constexpr int kAiLevels = kAiLevelCount;
QString aiLevelDescription(int level); // one friendly sentence for the setup dialogs

} // namespace plota
