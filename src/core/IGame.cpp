#include "IGame.h"

#include <QStringList>

#include <cmath>

namespace plota {

double scoreToChance(int score, double scale)
{
    if (score > 900000) // a forced win
        return 1.0;
    if (score < -900000)
        return 0.0;
    return 1.0 / (1.0 + std::exp(-double(score) / scale));
}

bool IGame::isLegal(const Move& m) const
{
    MoveList moves;
    legalMoves(moves);
    return moves.contains(m);
}

QString IGame::encodeMove(const Move& m)
{
    return QStringLiteral("%1:%2:%3").arg(m.from).arg(m.to).arg(m.flag);
}

bool IGame::decodeMove(const QString& text, Move& out) const
{
    const QStringList parts = text.split(QLatin1Char(':'));
    if (parts.size() != 3)
        return false;
    bool ok1 = false, ok2 = false, ok3 = false;
    const int from = parts[0].toInt(&ok1);
    const int to = parts[1].toInt(&ok2);
    const int flag = parts[2].toInt(&ok3);
    if (!ok1 || !ok2 || !ok3)
        return false;
    if (from < -1 || from > 4096 || to < 0 || to > 4096 || flag < -64 || flag > 64)
        return false;
    const Move m(from, to, flag);
    if (!isLegal(m))
        return false;
    out = m;
    return true;
}

} // namespace plota
