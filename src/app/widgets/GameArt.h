#pragma once

#include "GameTypes.h"

#include <QWidget>

class QVariantAnimation;

namespace plota {

// Small illustration of each game, used on cards and in dialogs.
void paintGameArt(QPainter& p, GameKind kind, const QRectF& rect, qreal phase = 0.0);
// A miniature piece representing one side of a game (X, red disc, white king, ...).
void paintSideToken(QPainter& p, GameKind kind, int seat, const QRectF& rect);

class SideToken : public QWidget {
    Q_OBJECT

public:
    explicit SideToken(QWidget* parent = nullptr);
    void setSide(GameKind kind, int seat);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    GameKind m_kind = GameKind::TicTacToe;
    int m_seat = 0;
};

class GameArtWidget : public QWidget {
    Q_OBJECT

public:
    explicit GameArtWidget(GameKind kind, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    GameKind m_kind;
};

// Game library card with hover animation.
class GameCard : public QWidget {
    Q_OBJECT

public:
    explicit GameCard(GameKind kind, QWidget* parent = nullptr);
    GameKind kind() const { return m_kind; }
    void setRatingText(const QString& text);
    void setMastery(int mask, int levels);       // computer levels beaten, one dot each (levels = 0 hides them)
    void setCornerText(const QString& text);     // e.g. collected stars, shown instead of the dots
    QSize sizeHint() const override { return { 270, 290 }; }
    QSize minimumSizeHint() const override { return { 220, 270 }; }

signals:
    void clicked(plota::GameKind kind);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void animateHover(bool in);

    GameKind m_kind;
    QString m_rating;
    QString m_corner;
    int m_mastery = 0;
    int m_levels = 0;
    qreal m_hover = 0.0;
    bool m_pressed = false;
    QVariantAnimation* m_anim = nullptr;
};

} // namespace plota
