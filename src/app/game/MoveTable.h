#pragma once

#include "GameTypes.h"
#include "game/Coach.h"

#include <QTableWidget>

namespace plota {

// The list of moves next to the board. Chess shows both sides on one line, the other games one move
// per line with the piece of the player. In a review the moves carry their marks and a click jumps
// to the position.
class MoveTable : public QTableWidget {
    Q_OBJECT

public:
    explicit MoveTable(QWidget* parent = nullptr);

    void reset(GameKind kind);
    void addMove(int seat, const QString& notation);
    int moveCount() const { return m_count; }
    void setGrade(int index, MoveGrade grade);
    void setCurrent(int ply); // highlights the last move that has been played (ply = moves played)
    void setClickable(bool on) { m_clickable = on; }

signals:
    void plyClicked(int ply); // moves played after the clicked one

private:
    QTableWidgetItem* itemFor(int index) const;

    GameKind m_kind = GameKind::Chess;
    int m_count = 0;
    int m_offset = 0; // 1 when the second side made the first move of the list
    int m_current = 0;
    bool m_clickable = false;
    QStringList m_notations;
};

} // namespace plota
