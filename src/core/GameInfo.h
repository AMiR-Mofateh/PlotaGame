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

    QString name() const;
    QString tagline() const;
    QString rules() const;
    QString sideName(int side) const;
};

const GameInfo& gameInfo(GameKind kind);
const std::array<GameKind, kGameCount>& allGames();
std::optional<GameKind> gameKindFromId(const QString& id);

QString describeEndReason(const QString& reason);
QString aiLevelName(int level);
int aiRating(int level);
constexpr int kAiLevels = 4;

} // namespace plota
