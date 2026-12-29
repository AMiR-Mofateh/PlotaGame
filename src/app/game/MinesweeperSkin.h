#pragma once

#include <QColor>
#include <QRectF>
#include <QString>

class QPainter;

namespace plota {

// The look of the field: tiles, open ground, numbers and flags. Campaign chapters each have their
// own skin; in the classic game the player picks one.
struct MinesweeperSkin {
    enum Id : int { Midnight = 0, Meadow, Dunes, Arctic, Ocean, Volcano };

    QColor tileTop[2];
    QColor tileBottom[2];
    QColor rim;        // light edge along a raised tile
    QColor open[2];    // uncovered ground
    QColor panel;      // frame around the field
    QColor flag[2];
    QColor pole;
    QColor chip;       // shards of a broken tile
    QColor accent;     // the colour of this world on cards and behind the field
    bool lightGround;  // dark numbers on a light ground
};

constexpr int kMinesweeperSkins = 6;
constexpr int kTileVariants = 4;

const MinesweeperSkin& minesweeperSkin(int id);
QString minesweeperSkinName(int id);
QColor minesweeperNumberColor(int number, int skin);
// Small decorations that make tiles look less uniform: grass, ripples, cracks. Variant 0 is plain.
void paintTileDetail(QPainter& p, const QRectF& body, int skin, int variant);
// A miniature field for pickers.
void paintSkinPreview(QPainter& p, const QRectF& rect, int skin);

} // namespace plota
