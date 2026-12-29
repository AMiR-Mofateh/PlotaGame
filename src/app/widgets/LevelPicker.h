#pragma once

#include <QWidget>

class QLabel;

namespace plota {

class TileGrid;

// Chooses the strength of the computer: five tiles with a mark on every level the player has
// already beaten, a sentence about the level and a suggestion based on recent results.
class LevelPicker : public QWidget {
    Q_OBJECT

public:
    explicit LevelPicker(const QString& gameId, QWidget* parent = nullptr);

    int level() const { return m_level; }
    void setLevel(int level);

signals:
    void levelChanged(int level);

private:
    QString m_game;
    int m_level = 0;
    int m_suggested = 0;
    TileGrid* m_tiles = nullptr;
    QLabel* m_text = nullptr;
};

} // namespace plota
