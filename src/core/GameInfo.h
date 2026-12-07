#pragma once

#include "GameTypes.h"

#include <QString>

#include <array>
#include <optional>

namespace plota {

// Static metadata about each game (names, rules, side names), all translatable.
struct GameInfo {
    GameKind kind;
    const char* id;    // stable identifier used in saves and the network protocol
    int typicalMinutes;
    int players;       // 1 (solo puzzle), 2 (board games) or 4 (Spades)

    bool isBoardGame() const { return players == 2; }
    bool isRated() const { return players != 1; } // solo games keep records instead of a rating

    QString name() const;
    QString tagline() const;
    QString rules() const;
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
constexpr int kAiLevels = 4;

} // namespace plota
