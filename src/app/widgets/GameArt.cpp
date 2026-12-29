#include "GameArt.h"

#include "AppContext.h"
#include "GameInfo.h"
#include "Icons.h"
#include "Theme.h"
#include "game/BoardView.h"
#include "game/boards/ChessView.h"
#include "game/MinesweeperSkin.h"
#include "game/MinesweeperView.h"
#include "games/Spades.h"
#include "widgets/CardArt.h"
#include "widgets/UnoArt.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>

#include <cmath>

namespace plota {

using namespace boardpaint;

namespace {

QRectF centeredSquare(const QRectF& r, qreal size)
{
    return QRectF(r.center().x() - size / 2, r.center().y() - size / 2, size, size);
}

void artChess(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal size = r.height() * 0.86;
    const QRectF b = centeredSquare(r, size).translated(-size * 0.28, 0);
    const qreal c = size / 4;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            p.setPen(Qt::NoPen);
            p.setBrush((row + col) % 2 ? QColor(0x7F, 0x93, 0xAD) : QColor(0xE3, 0xE8, 0xEF));
            p.drawRect(QRectF(b.left() + col * c, b.top() + row * c, c, c));
        }
    ChessView::paintPiece(p, QPointF(b.left() + 1.5 * c, b.top() + 2.5 * c), c, 2, true);
    ChessView::paintPiece(p, QPointF(b.left() + 2.5 * c, b.top() + 0.5 * c), c, 6, false);
    ChessView::paintPiece(p, QPointF(b.left() + 0.5 * c, b.top() + 1.5 * c), c, 1, false);
    const qreal bob = std::sin(phase * M_PI) * size * 0.03;
    ChessView::paintPiece(p, QPointF(b.right() + size * 0.36, r.center().y() - bob), size * 0.62, 5, true);
}

void artConnectFour(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal c = r.height() * 0.19;
    const int cols = 5, rows = 4;
    const QRectF b(r.center().x() - c * cols / 2, r.bottom() - c * rows - r.height() * 0.06, c * cols, c * rows);
    const int grid[4][5] = { { -1, -1, -1, -1, -1 }, { -1, -1, 1, -1, -1 }, { -1, 0, 0, 1, -1 }, { 1, 0, 1, 0, 0 } };
    const QColor colors[2] = { QColor(0xF4, 0x3F, 0x5E), QColor(0xFB, 0xBF, 0x24) };
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col)
            if (grid[row][col] >= 0)
                disc(p, QPointF(b.left() + (col + 0.5) * c, b.top() + (row + 0.5) * c), c * 0.38, colors[grid[row][col]]);
    QPainterPath board;
    board.setFillRule(Qt::OddEvenFill);
    board.addRoundedRect(b, c * 0.3, c * 0.3);
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col)
            board.addEllipse(QPointF(b.left() + (col + 0.5) * c, b.top() + (row + 0.5) * c), c * 0.38, c * 0.38);
    QLinearGradient g(b.topLeft(), b.bottomLeft());
    g.setColorAt(0, QColor(0x2F, 0x5B, 0xE8));
    g.setColorAt(1, QColor(0x1C, 0x36, 0xA8));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(board);
    const qreal drop = (1.0 - phase) * c * 0.25;
    disc(p, QPointF(b.left() + 3.5 * c, b.top() - c * 0.62 - drop), c * 0.38, colors[0]);
}

void artOthello(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal size = r.height() * 0.86;
    const QRectF b = centeredSquare(r, size);
    QRadialGradient felt(b.center(), size * 0.8);
    felt.setColorAt(0, QColor(0x14, 0x8A, 0x55));
    felt.setColorAt(1, QColor(0x0B, 0x5E, 0x3A));
    p.setPen(Qt::NoPen);
    p.setBrush(felt);
    p.drawRoundedRect(b, 8, 8);
    const qreal c = size / 4;
    p.setPen(QPen(QColor(0, 0, 0, 90), 1.2));
    for (int i = 1; i < 4; ++i) {
        p.drawLine(QPointF(b.left() + i * c, b.top()), QPointF(b.left() + i * c, b.bottom()));
        p.drawLine(QPointF(b.left(), b.top() + i * c), QPointF(b.right(), b.top() + i * c));
    }
    const int cells[4][4] = { { -1, 1, -1, -1 }, { -1, 0, 1, -1 }, { 0, 1, 0, -1 }, { -1, -1, 0, 1 } };
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            if (cells[row][col] >= 0)
                stone(p, QPointF(b.left() + (col + 0.5) * c, b.top() + (row + 0.5) * c), c * 0.4, cells[row][col] == 0);
    // A disc mid-flip.
    const qreal sx = std::abs(std::cos(phase * M_PI * 0.5 + 0.6));
    p.save();
    p.translate(b.left() + 3.5 * c, b.top() + 0.5 * c);
    p.scale(std::max(0.05, sx), 1.0);
    stone(p, QPointF(0, 0), c * 0.4, phase > 0.5);
    p.restore();
}

void artCheckers(QPainter& p, const QRectF& r, qreal)
{
    const qreal size = r.height() * 0.86;
    const QRectF b = centeredSquare(r, size);
    const qreal c = size / 4;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            p.setPen(Qt::NoPen);
            p.setBrush((row + col) % 2 ? QColor(0x8A, 0x5A, 0x36) : QColor(0xEF, 0xD9, 0xB0));
            p.drawRect(QRectF(b.left() + col * c, b.top() + row * c, c, c));
        }
    const QColor red(0xDC, 0x26, 0x26), white(0xF3, 0xEC, 0xDA);
    auto piece = [&](int row, int col, const QColor& color, bool king) {
        const QPointF ctr(b.left() + (col + 0.5) * c, b.top() + (row + 0.5) * c);
        softShadow(p, ctr, c * 0.38, 0.8);
        disc(p, ctr, c * 0.38, color);
        if (king)
            icons::paint(p, icons::Icon::Crown, QRectF(ctr.x() - c * 0.2, ctr.y() - c * 0.22, c * 0.4, c * 0.4), QColor(0xF5, 0xB9, 0x1E), 1.3);
    };
    piece(0, 1, white, false);
    piece(1, 2, white, false);
    piece(2, 1, red, true);
    piece(3, 2, red, false);
    piece(3, 0, red, false);
}

void artGomoku(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal size = r.height() * 0.88;
    const QRectF b = centeredSquare(r, size);
    QLinearGradient wood(b.topLeft(), b.bottomRight());
    wood.setColorAt(0, QColor(0xE8, 0xC0, 0x7D));
    wood.setColorAt(1, QColor(0xC8, 0x95, 0x4E));
    p.setPen(Qt::NoPen);
    p.setBrush(wood);
    p.drawRoundedRect(b, 8, 8);
    const int n = 7;
    const qreal s = size / (n + 0.2);
    const QPointF o(b.left() + s * 0.6, b.top() + s * 0.6);
    p.setPen(QPen(QColor(0x4A, 0x31, 0x1A, 190), 1.1));
    for (int i = 0; i < n; ++i) {
        p.drawLine(o + QPointF(0, i * s), o + QPointF((n - 1) * s, i * s));
        p.drawLine(o + QPointF(i * s, 0), o + QPointF(i * s, (n - 1) * s));
    }
    const int black[][2] = { { 1, 1 }, { 2, 2 }, { 3, 3 }, { 4, 4 } };
    const int white[][2] = { { 1, 3 }, { 2, 4 }, { 4, 2 }, { 3, 5 } };
    for (const auto& w : white)
        stone(p, o + QPointF(w[1] * s, w[0] * s), s * 0.44, false);
    for (const auto& k : black)
        stone(p, o + QPointF(k[1] * s, k[0] * s), s * 0.44, true);
    stone(p, o + QPointF(5 * s, 5 * s), s * 0.44 * (0.8 + 0.2 * phase), true, 0.55 + 0.45 * phase);
}

void artDots(QPainter& p, const QRectF& r, qreal phase)
{
    const int cols = 4, rows = 3;
    const qreal s = std::min(r.width() / (cols + 1.4), r.height() / (rows + 0.9));
    const QPointF o(r.center().x() - s * cols / 2, r.center().y() - s * rows / 2);
    const QColor blue = theme::seatColor(GameKind::DotsAndBoxes, 0), orange = theme::seatColor(GameKind::DotsAndBoxes, 1);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::withAlpha(blue, 70));
    p.drawRoundedRect(QRectF(o + QPointF(s * 0.1, s * 0.1), QSizeF(s * 0.8, s * 0.8)), 4, 4);
    p.setBrush(theme::withAlpha(orange, 70));
    p.drawRoundedRect(QRectF(o + QPointF(s * 2.1, s * 1.1), QSizeF(s * 0.8, s * 0.8)), 4, 4);
    auto line = [&](QPointF a, QPointF b, const QColor& col) {
        p.setPen(QPen(col, s * 0.09, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(o + a * s, o + b * s);
    };
    line({ 0, 0 }, { 1, 0 }, blue);
    line({ 0, 0 }, { 0, 1 }, orange);
    line({ 0, 1 }, { 1, 1 }, blue);
    line({ 1, 0 }, { 1, 1 }, blue);
    line({ 2, 1 }, { 3, 1 }, orange);
    line({ 2, 2 }, { 3, 2 }, blue);
    line({ 3, 1 }, { 3, 2 }, orange);
    line({ 2, 1 }, { 2, 2 }, orange);
    line({ 1, 2 }, { 1, 3 }, blue);
    line({ 3, 0 }, { 4, 0 }, orange);
    const QPointF a(1, 2), b(2, 2);
    p.setPen(QPen(theme::withAlpha(blue, 200), s * 0.09, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(o + a * s, o + (a + (b - a) * std::clamp(phase, 0.0, 1.0)) * s);
    for (int row = 0; row <= rows; ++row)
        for (int col = 0; col <= cols; ++col) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0xE2, 0xE8, 0xF0));
            p.drawEllipse(o + QPointF(col * s, row * s), s * 0.09, s * 0.09);
        }
}

void artMancala(QPainter& p, const QRectF& r, qreal)
{
    const qreal h = r.height() * 0.72;
    const qreal w = std::min(r.width() * 0.92, h * 2.4);
    const QRectF b(r.center().x() - w / 2, r.center().y() - h / 2, w, h);
    QLinearGradient wood(b.topLeft(), b.bottomLeft());
    wood.setColorAt(0, QColor(0x9A, 0x63, 0x34));
    wood.setColorAt(1, QColor(0x6B, 0x41, 0x1F));
    p.setPen(Qt::NoPen);
    p.setBrush(wood);
    p.drawRoundedRect(b, h * 0.22, h * 0.22);
    const qreal storeW = w * 0.13;
    const QColor pit(0x3A, 0x21, 0x0E);
    const QRectF ls(b.left() + h * 0.08, b.top() + h * 0.1, storeW, h * 0.8);
    const QRectF rs(b.right() - h * 0.08 - storeW, b.top() + h * 0.1, storeW, h * 0.8);
    p.setBrush(pit);
    p.drawRoundedRect(ls, storeW / 2, storeW / 2);
    p.drawRoundedRect(rs, storeW / 2, storeW / 2);
    const qreal innerL = ls.right() + h * 0.08, innerR = rs.left() - h * 0.08;
    const qreal cw = (innerR - innerL) / 4;
    const QColor seeds[] = { QColor(0xF8, 0x71, 0x71), QColor(0x60, 0xA5, 0xFA), QColor(0x34, 0xD3, 0x99), QColor(0xFB, 0xBF, 0x24) };
    for (int row = 0; row < 2; ++row)
        for (int col = 0; col < 4; ++col) {
            const QPointF c(innerL + (col + 0.5) * cw, b.top() + h * (row == 0 ? 0.3 : 0.7));
            const qreal pr = std::min(cw, h * 0.4) * 0.42;
            p.setBrush(pit);
            p.drawEllipse(c, pr, pr);
            const int n = 2 + (row * 4 + col) % 3;
            for (int k = 0; k < n; ++k) {
                const qreal a = k * 2.4 + col;
                disc(p, c + QPointF(std::cos(a), std::sin(a)) * pr * 0.42, pr * 0.3, seeds[(k + col) % 4]);
            }
        }
    for (int k = 0; k < 5; ++k)
        disc(p, QPointF(rs.center().x() + std::sin(k * 2.1) * storeW * 0.2, rs.bottom() - storeW * 0.4 - k * storeW * 0.32), storeW * 0.22, seeds[k % 4]);
}

void artTicTacToe(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal size = r.height() * 0.84;
    const QRectF b = centeredSquare(r, size);
    const qreal s = size / 3;
    p.setPen(QPen(QColor(255, 255, 255, 80), s * 0.06, Qt::SolidLine, Qt::RoundCap));
    for (int i = 1; i < 3; ++i) {
        p.drawLine(QPointF(b.left() + i * s, b.top() + 4), QPointF(b.left() + i * s, b.bottom() - 4));
        p.drawLine(QPointF(b.left() + 4, b.top() + i * s), QPointF(b.right() - 4, b.top() + i * s));
    }
    const QColor x = theme::seatColor(GameKind::TicTacToe, 0), o = theme::seatColor(GameKind::TicTacToe, 1);
    auto drawX = [&](int cell) {
        const QPointF c(b.left() + (cell % 3 + 0.5) * s, b.top() + (cell / 3 + 0.5) * s);
        const qreal k = s * 0.26;
        p.setPen(QPen(x, s * 0.1, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(-k, -k), c + QPointF(k, k));
        p.drawLine(c + QPointF(k, -k), c + QPointF(-k, k));
    };
    auto drawO = [&](int cell) {
        const QPointF c(b.left() + (cell % 3 + 0.5) * s, b.top() + (cell / 3 + 0.5) * s);
        p.setPen(QPen(o, s * 0.1, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, s * 0.27, s * 0.27);
    };
    drawX(0);
    drawX(4);
    drawO(2);
    drawO(5);
    drawX(8);
    const QPointF a(b.left() + 0.3 * s, b.top() + 0.3 * s), e(b.right() - 0.3 * s, b.bottom() - 0.3 * s);
    p.setPen(QPen(QColor(255, 255, 255, 220), s * 0.05, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, a + (e - a) * (0.6 + 0.4 * phase));
}

void artUltimate(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal size = r.height() * 0.92;
    const QRectF b = centeredSquare(r, size);
    const qreal gap = size * 0.035;
    const qreal s = (size - 2 * gap) / 3;
    const QColor x = theme::seatColor(GameKind::UltimateTicTacToe, 0), o = theme::seatColor(GameKind::UltimateTicTacToe, 1);
    auto mark = [&](const QRectF& cell, int owner, qreal alpha) {
        const QPointF c = cell.center();
        const qreal k = cell.width() * 0.28;
        p.setPen(QPen(theme::withAlpha(owner == 0 ? x : o, int(255 * alpha)), cell.width() * 0.11, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        if (owner == 0) {
            p.drawLine(c + QPointF(-k, -k), c + QPointF(k, k));
            p.drawLine(c + QPointF(k, -k), c + QPointF(-k, k));
        } else {
            p.drawEllipse(c, k, k);
        }
    };
    static const int kSmall[9][9] = {
        { -1, 1, -1, -1, -1, 0, -1, -1, -1 }, { -1, -1, -1, 0, -1, -1, -1, 1, -1 }, { -1, -1, -1, -1, -1, -1, -1, -1, -1 },
        { 0, -1, -1, -1, 1, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1, -1, -1, -1, -1 }, { -1, -1, 1, -1, 0, -1, -1, -1, -1 },
        { -1, -1, -1, -1, -1, -1, -1, -1, -1 }, { 1, -1, -1, -1, -1, 0, -1, -1, 1 }, { -1, -1, 0, -1, -1, -1, 1, -1, -1 },
    };
    static const int kOwner[9] = { -1, -1, 1, -1, 0, -1, 0, -1, -1 };
    for (int i = 0; i < 9; ++i) {
        const QRectF f(b.left() + (i % 3) * (s + gap), b.top() + (i / 3) * (s + gap), s, s);
        const QColor tint = kOwner[i] == 0 ? x : (kOwner[i] == 1 ? o : QColor(255, 255, 255));
        const bool active = i == 1;
        p.setPen(QPen(active ? theme::withAlpha(x, int(130 + 90 * phase)) : theme::withAlpha(tint, 45), active ? 1.8 : 1));
        p.setBrush(theme::withAlpha(tint, kOwner[i] >= 0 ? 45 : 14));
        p.drawRoundedRect(f, s * 0.12, s * 0.12);
        if (kOwner[i] >= 0) {
            mark(f, kOwner[i], 1.0);
            continue;
        }
        const qreal c = s / 3;
        p.setPen(QPen(QColor(255, 255, 255, 46), 0.9));
        for (int k = 1; k < 3; ++k) {
            p.drawLine(QPointF(f.left() + k * c, f.top() + c * 0.3), QPointF(f.left() + k * c, f.bottom() - c * 0.3));
            p.drawLine(QPointF(f.left() + c * 0.3, f.top() + k * c), QPointF(f.right() - c * 0.3, f.top() + k * c));
        }
        for (int k = 0; k < 9; ++k)
            if (kSmall[i][k] >= 0)
                mark(QRectF(f.left() + (k % 3) * c, f.top() + (k / 3) * c, c, c), kSmall[i][k], 0.95);
    }
}

void artMinesweeper(QPainter& p, const QRectF& r, qreal phase)
{
    const qreal c = r.height() * 0.24;
    const int cols = 5;
    const int rows = 3;
    const QRectF b(r.center().x() - c * cols / 2, r.center().y() - c * rows / 2, c * cols, c * rows);
    // 0 hidden tile, -1 open and empty, 1..3 numbers, 9 flag, 10 mine
    const int grid[3][5] = { { -1, 1, 9, 2, 0 }, { -1, 1, 2, 10, 0 }, { -1, -1, 1, 1, 0 } };
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x0B, 0x11, 0x22));
    p.drawRoundedRect(b.adjusted(-c * 0.18, -c * 0.18, c * 0.18, c * 0.18), c * 0.3, c * 0.3);
    QFont f = theme::font(10, QFont::Black);
    f.setPixelSize(std::max(6, int(c * 0.6)));
    p.setFont(f);
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            const QRectF cell(b.left() + col * c, b.top() + row * c, c, c);
            const int v = grid[row][col];
            if (v == 0 || v == 9) {
                QLinearGradient g(cell.topLeft(), cell.bottomLeft());
                g.setColorAt(0, QColor(0x3A, 0x48, 0x75));
                g.setColorAt(1, QColor(0x2A, 0x35, 0x5A));
                p.setPen(Qt::NoPen);
                p.setBrush(g);
                p.drawRoundedRect(cell.adjusted(c * 0.05, c * 0.05, -c * 0.05, -c * 0.05), c * 0.16, c * 0.16);
                if (v == 9)
                    MinesweeperView::paintFlag(p, cell, 1.0 + 0.08 * std::sin(phase * M_PI));
                continue;
            }
            p.setPen(QPen(QColor(255, 255, 255, 14), 1));
            p.setBrush(QColor(0x10, 0x17, 0x2B));
            p.drawRect(cell);
            if (v == 10) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0xB9, 0x1C, 0x1C));
                p.drawRect(cell);
                MinesweeperView::paintMine(p, cell.center(), c * 0.34);
            } else if (v > 0) {
                p.setPen(minesweeperNumberColor(v, MinesweeperSkin::Midnight));
                p.drawText(cell, Qt::AlignCenter, QString::number(v));
            }
        }
    }
}

void artSpades(QPainter& p, const QRectF& r, qreal phase)
{
    using namespace cards;
    const qreal h = r.height() * 0.78;
    const qreal w = h / 1.45;
    const QPointF base(r.center().x(), r.center().y() + h * 0.06);
    struct Fan {
        int card;
        qreal angle;
        qreal dx;
        qreal lift;
    };
    const qreal bob = std::sin(phase * M_PI) * h * 0.05;
    const Fan fan[] = {
        { cardOf(kDiamonds, 9), -24, -w * 0.78, 0 },
        { cardOf(kHearts, 11), -9, -w * 0.28, 0 },
        { cardOf(kSpades, 12), 7, w * 0.24, h * 0.08 + bob },
        { cardOf(kClubs, 10), 21, w * 0.74, 0 },
    };
    for (const Fan& c : fan) {
        p.save();
        p.translate(base + QPointF(c.dx, 0));
        p.rotate(c.angle);
        const QRectF card(-w / 2, -h / 2 - c.lift, w, h);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawRoundedRect(card.translated(2, 4), cardart::cornerRadius(card), cardart::cornerRadius(card));
        cardart::paintFace(p, card, c.card);
        p.restore();
    }
}

void artUno(QPainter& p, const QRectF& r, qreal phase)
{
    using namespace uno;
    const qreal h = r.height() * 0.78;
    const qreal w = h / 1.5;
    const QPointF base(r.center().x(), r.center().y() + h * 0.06);
    struct Fan {
        Card card;
        qreal angle;
        qreal dx;
        qreal lift;
    };
    const qreal bob = std::sin(phase * M_PI) * h * 0.05;
    const Fan fan[] = {
        { Card { Blue, 7 }, -24, -w * 0.8, 0 },
        { Card { Yellow, Reverse }, -9, -w * 0.28, 0 },
        { Card { NoColor, WildDrawFour }, 7, w * 0.24, h * 0.08 + bob },
        { Card { Red, DrawTwo }, 21, w * 0.76, 0 },
    };
    for (const Fan& c : fan) {
        p.save();
        p.translate(base + QPointF(c.dx, 0));
        p.rotate(c.angle);
        const QRectF card(-w / 2, -h / 2 - c.lift, w, h);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawRoundedRect(card.translated(2, 4), unoart::cornerRadius(card), unoart::cornerRadius(card));
        unoart::paintFace(p, card, c.card);
        p.restore();
    }
}

} // namespace

void paintGameArt(QPainter& p, GameKind kind, const QRectF& rect, qreal phase)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    switch (kind) {
    case GameKind::Chess: artChess(p, rect, phase); break;
    case GameKind::ConnectFour: artConnectFour(p, rect, phase); break;
    case GameKind::Othello: artOthello(p, rect, phase); break;
    case GameKind::Checkers: artCheckers(p, rect, phase); break;
    case GameKind::Gomoku: artGomoku(p, rect, phase); break;
    case GameKind::DotsAndBoxes: artDots(p, rect, phase); break;
    case GameKind::Mancala: artMancala(p, rect, phase); break;
    case GameKind::TicTacToe: artTicTacToe(p, rect, phase); break;
    case GameKind::Minesweeper: artMinesweeper(p, rect, phase); break;
    case GameKind::Spades: artSpades(p, rect, phase); break;
    case GameKind::Uno: artUno(p, rect, phase); break;
    case GameKind::UltimateTicTacToe: artUltimate(p, rect, phase); break;
    }
    p.restore();
}

void paintSideToken(QPainter& p, GameKind kind, int seat, const QRectF& rect)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF c = rect.center();
    const qreal r = std::min(rect.width(), rect.height()) * 0.42;
    switch (kind) {
    case GameKind::TicTacToe:
    case GameKind::UltimateTicTacToe: {
        const QColor col = theme::seatColor(kind, seat);
        p.setPen(QPen(col, r * 0.32, Qt::SolidLine, Qt::RoundCap));
        if (seat == 0) {
            p.drawLine(c + QPointF(-r * 0.7, -r * 0.7), c + QPointF(r * 0.7, r * 0.7));
            p.drawLine(c + QPointF(r * 0.7, -r * 0.7), c + QPointF(-r * 0.7, r * 0.7));
        } else {
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(c, r * 0.75, r * 0.75);
        }
        break;
    }
    case GameKind::ConnectFour:
        disc(p, c, r, seat == 0 ? QColor(0xF4, 0x3F, 0x5E) : QColor(0xFB, 0xBF, 0x24));
        break;
    case GameKind::Othello:
    case GameKind::Gomoku:
        stone(p, c, r, seat == 0);
        if (seat == 0) {
            p.setPen(QPen(QColor(255, 255, 255, 60), 1));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(c, r, r);
        }
        break;
    case GameKind::Checkers:
        disc(p, c, r, seat == 0 ? QColor(0xDC, 0x26, 0x26) : QColor(0xF3, 0xEC, 0xDA));
        break;
    case GameKind::Chess:
        ChessView::paintPiece(p, c, r * 2.3, 6, seat == 0);
        break;
    case GameKind::DotsAndBoxes: {
        const QColor col = theme::seatColor(kind, seat);
        p.setPen(QPen(col, r * 0.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c + QPointF(-r * 0.8, 0), c + QPointF(r * 0.8, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(c + QPointF(-r * 0.9, 0), r * 0.22, r * 0.22);
        p.drawEllipse(c + QPointF(r * 0.9, 0), r * 0.22, r * 0.22);
        break;
    }
    case GameKind::Mancala:
        disc(p, c, r * 0.8, theme::seatColor(kind, seat));
        break;
    case GameKind::Minesweeper:
        MinesweeperView::paintFlag(p, QRectF(c.x() - r * 1.1, c.y() - r * 1.1, r * 2.2, r * 2.2));
        break;
    case GameKind::Spades: {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::seatColor(kind, seat));
        p.drawPath(cardart::suitPath(cards::kSpades, QRectF(c.x() - r, c.y() - r, r * 2, r * 2)));
        break;
    }
    case GameKind::Uno:
        unoart::paintColorWheel(p, c, r * 0.9);
        break;
    }
    p.restore();
}

SideToken::SideToken(QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(22, 22);
}

void SideToken::setSide(GameKind kind, int seat)
{
    m_kind = kind;
    m_seat = seat;
    update();
}

void SideToken::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    paintSideToken(p, m_kind, m_seat, rect());
}

GameArtWidget::GameArtWidget(GameKind kind, QWidget* parent)
    : QWidget(parent)
    , m_kind(kind)
{
    setMinimumSize(200, 120);
}

void GameArtWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, theme::withAlpha(theme::gameColor(m_kind), 70));
    g.setColorAt(1, theme::withAlpha(theme::gameColor(m_kind), 15));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(r, 14, 14);
    paintGameArt(p, m_kind, r.adjusted(10, 10, -10, -10), 1.0);
}

// ---------------------------------------------------------------------------

GameCard::GameCard(GameKind kind, QWidget* parent)
    : QWidget(parent)
    , m_kind(kind)
    , m_anim(new QVariantAnimation(this))
{
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(286);
    m_anim->setDuration(200);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_hover = v.toReal();
        update();
    });
    setToolTip(gameInfo(kind).tagline());
}

void GameCard::setRatingText(const QString& text)
{
    m_rating = text;
    update();
}

void GameCard::animateHover(bool in)
{
    m_anim->stop();
    if (app().animationFactor() <= 0) {
        m_hover = in ? 1.0 : 0.0;
        update();
        return;
    }
    m_anim->setStartValue(m_hover);
    m_anim->setEndValue(in ? 1.0 : 0.0);
    m_anim->start();
}

void GameCard::enterEvent(QEnterEvent*)
{
    animateHover(true);
}

void GameCard::leaveEvent(QEvent*)
{
    m_pressed = false;
    animateHover(false);
}

void GameCard::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressed = true;
        update();
    }
}

void GameCard::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_pressed && rect().contains(event->position().toPoint())) {
        m_pressed = false;
        update();
        app().play(Sfx::Click);
        emit clicked(m_kind);
    }
    m_pressed = false;
}

void GameCard::setMastery(int mask, int levels)
{
    m_mastery = mask;
    m_levels = levels;
    update();
}

void GameCard::setCornerText(const QString& text)
{
    m_corner = text;
    update();
}

void GameCard::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent = theme::gameColor(m_kind);
    const qreal lift = m_hover * 4.0 - (m_pressed ? 2.0 : 0.0);
    const QRectF r = QRectF(rect()).adjusted(8, 10, -8, -8).translated(0, -lift);
    // Positions are written left to right and mirrored for Persian.
    const bool rtl = isRightToLeft();
    const auto mirrored = [&](const QRectF& x) { return rtl ? QRectF(r.left() + r.right() - x.right(), x.top(), x.width(), x.height()) : x; };

    // Glow shadow.
    p.setPen(Qt::NoPen);
    for (int i = 5; i >= 1; --i) {
        QColor shadow = theme::mix(QColor(0, 0, 0), accent, m_hover * 0.6);
        shadow.setAlpha(int((12 + 10 * m_hover) * (6 - i) / 5));
        p.setBrush(shadow);
        const qreal grow = i * (2.0 + m_hover * 1.5);
        p.drawRoundedRect(r.adjusted(-grow, -grow * 0.4, grow, grow * 1.3), 18 + grow, 18 + grow);
    }

    QLinearGradient bg(r.topLeft(), r.bottomLeft());
    bg.setColorAt(0, theme::mix(QColor(0x18, 0x20, 0x3A), accent, 0.20 + 0.10 * m_hover));
    bg.setColorAt(0.55, QColor(0x15, 0x1C, 0x33));
    bg.setColorAt(1, QColor(0x12, 0x18, 0x2C));
    p.setPen(QPen(theme::mix(QColor(255, 255, 255, 26), accent, m_hover * 0.8), 1.2));
    p.setBrush(bg);
    p.drawRoundedRect(r, 18, 18);

    const QRectF art(r.left() + 14, r.top() + 14, r.width() - 28, r.height() * 0.52);
    QRadialGradient spot(art.center(), art.width() * 0.6);
    spot.setColorAt(0, theme::withAlpha(accent, int(55 + 35 * m_hover)));
    spot.setColorAt(1, theme::withAlpha(accent, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(spot);
    p.drawRoundedRect(art, 14, 14);
    paintGameArt(p, m_kind, art.adjusted(6, 6, -6, -6), m_hover);

    // Corner: which computer levels were beaten, or collected stars.
    if (m_levels > 0) {
        const qreal dot = 7;
        const qreal gap = 5;
        const QRectF pill = mirrored(QRectF(r.left() + 14, r.top() + 14, m_levels * dot + (m_levels - 1) * gap + 16, 19));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(8, 12, 24, 150));
        p.drawRoundedRect(pill, 9.5, 9.5);
        for (int i = 0; i < m_levels; ++i) {
            const int slot = rtl ? m_levels - 1 - i : i;
            const QRectF spotRect(pill.left() + 8 + slot * (dot + gap), pill.center().y() - dot / 2, dot, dot);
            const bool beaten = (m_mastery >> i) & 1;
            p.setPen(beaten ? QPen(Qt::NoPen) : QPen(QColor(255, 255, 255, 70), 1));
            p.setBrush(beaten ? QBrush(theme::levelColor(i)) : QBrush(Qt::NoBrush));
            p.drawEllipse(spotRect);
        }
    } else if (!m_corner.isEmpty()) {
        QFont cf = theme::font(8.8, QFont::Bold);
        p.setFont(cf);
        const QRectF pill = mirrored(QRectF(r.left() + 14, r.top() + 14, QFontMetricsF(cf).horizontalAdvance(m_corner) + 20, 21));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(8, 12, 24, 150));
        p.drawRoundedRect(pill, 10.5, 10.5);
        p.setPen(theme::kWarning);
        p.drawText(pill, Qt::AlignCenter, m_corner);
    }

    const GameInfo& info = gameInfo(m_kind);
    const qreal textLeft = r.left() + 18;
    const qreal textW = r.width() - 36;
    p.setPen(theme::kText);
    p.setFont(theme::font(13, QFont::Bold));
    const QRectF titleRect(textLeft, art.bottom() + 12, textW, 26);
    p.drawText(titleRect, Qt::AlignLeading | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(info.name(), Qt::ElideRight, textW));

    p.setFont(theme::font(9.2));
    p.setPen(theme::kTextDim);
    const QRectF tagRect(textLeft, titleRect.bottom() + 2, textW, 40);
    p.drawText(tagRect, Qt::AlignLeading | Qt::AlignTop | Qt::TextWordWrap, info.tagline());

    // Footer: ways to play on one side, rating or record on the other.
    const qreal footerY = r.bottom() - 30;
    const qreal iconSize = 16;
    qreal x = textLeft;
    const auto icon = [&](icons::Icon id) {
        icons::paint(p, id, mirrored(QRectF(x, footerY + 2, iconSize, iconSize)), theme::kTextMuted);
        x += iconSize + 9;
    };
    if (info.players == 2) {
        for (icons::Icon id : { icons::Icon::Robot, icons::Icon::Users, icons::Icon::Online })
            icon(id);
    } else {
        // Solo puzzle, four-player card game, or UNO (computer and online).
        icon(info.players == 1 ? icons::Icon::Profile : icons::Icon::Robot);
        if (info.players > 4)
            icon(icons::Icon::Online);
        p.setFont(theme::font(8.6, QFont::Medium));
        p.setPen(theme::kTextMuted);
        p.drawText(mirrored(QRectF(x, footerY, 110, iconSize + 4)), Qt::AlignLeading | Qt::AlignVCenter,
                   info.players == 1 ? tr("Solo") : (info.players > 4 ? tr("2-8 players") : tr("4 players")));
    }
    if (!m_rating.isEmpty()) {
        QFont rf = theme::font(9, QFont::Bold);
        p.setFont(rf);
        const qreal w = QFontMetricsF(rf).horizontalAdvance(m_rating) + 22;
        const QRectF badge = mirrored(QRectF(r.right() - 16 - w, footerY, w, 22));
        p.setPen(Qt::NoPen);
        p.setBrush(theme::withAlpha(accent, 50));
        p.drawRoundedRect(badge, 11, 11);
        p.setPen(accent.lighter(150));
        p.drawText(badge, Qt::AlignCenter, m_rating);
    } else {
        p.setFont(theme::font(9, QFont::DemiBold));
        p.setPen(theme::withAlpha(accent.lighter(140), int(140 + 115 * m_hover)));
        p.drawText(mirrored(QRectF(r.right() - 106, footerY, 90, 22)), Qt::AlignTrailing | Qt::AlignVCenter,
                   QCoreApplication::translate("plota::GameCard", "Play now"));
    }
}

} // namespace plota
