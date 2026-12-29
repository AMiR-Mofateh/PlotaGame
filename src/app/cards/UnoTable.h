#pragma once

#include "games/Uno.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QWidget>

#include <deque>
#include <vector>

class QTimer;

namespace plota {

class UnoController;

// The UNO table: seats around an oval table, the local player's hand, the draw and
// discard piles, the direction ring in the colour in play, and every animation (dealing,
// card flights, draws, Skip / +2 / UNO bubbles, catching a missed UNO call).
class UnoTable : public QWidget {
    Q_OBJECT

public:
    explicit UnoTable(QWidget* parent = nullptr);

    void setController(UnoController* controller);
    void noteClickedCard(int handIndex); // the next "play" flight starts from this card
    void showHint(int handIndex);        // -1 clears

    QPointF pointForHandIndex(int handIndex) const; // tests and demos
    QRectF drawPileRect() const;
    QRectF catchRect(int seat) const;
    QRectF seatRect(int seat) const;
    QPointF seatAnchor(int seat) const;
    bool isAnimating() const;
    QSize sizeHint() const override { return { 960, 640 }; }
    QSize minimumSizeHint() const override { return { 620, 460 }; }

signals:
    void cardClicked(int handIndex);
    void drawClicked();
    void catchClicked(int seat);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    // Where a flight starts or ends. The table may get its final size while cards are in the air, so
    // the points are only worked out when they are painted.
    struct Spot {
        enum Place { Free, Deck, Discard, OwnHand, Seat };
        Place place = Free;
        QPointF offset; // from the place; the position itself when it is free
    };
    struct Flight {
        int code = -1; // uno card code, -1 = face down
        Spot from, to;
        qreal fromAngle = 0, toAngle = 0;
        qreal fromScale = 1, toScale = 1;
        qint64 start = 0;
        int ms = 300;
        bool flip = false;  // turns face up on the way
        int land = 0;       // 0 discard, 1 opponent hand, 2 own hand, 3 nothing
        int seat = -1;
        int color = uno::NoColor;
        bool landed = false;
    };
    struct Bubble {
        QString text;
        QColor color;
        int seat = -1;
        qint64 start = 0;
        int ms = 1300;
    };
    struct Pile {
        uno::Card card;
        qreal angle = 0;
        QPointF offset;
    };
    struct Placed {
        int index; // index in the view's hand
        QPointF centre;
        qreal angle;
    };

    qint64 now() const { return m_clock.elapsed(); }
    qreal pace() const;
    void onUpdated(const std::vector<uno::Event>& events);
    void resetVisuals();
    void wake(); // something moves: full frames until the table has settled
    void tick();

    int relative(int seat) const; // 0 = the local player
    QSizeF cardSize() const;
    QPointF centre() const;
    QPointF discardPoint() const;
    QPointF deckPoint() const;
    QPointF handTarget() const;
    QPointF seatTarget(int seat) const; // where the cards of another player lie
    QRectF handBounds() const;          // our fan with its glow, wherever the mouse is
    QPointF pointOf(const Spot& spot, int seat) const;
    std::vector<Placed> handLayout() const;
    std::vector<int> sortedHand() const; // display order of the view's hand
    int handIndexAt(const QPointF& pos) const;
    int shownCount(int seat) const;

    void paintCard(QPainter& p, int code, const QPointF& centre, qreal angle, qreal scale, qreal opacity = 1.0,
                   qreal flipX = 1.0);
    void paintSeat(QPainter& p, int seat);
    const QPixmap& opponentFan(int shown, qreal spread); // cached face-down fan, centred
    void paintCentre(QPainter& p, qint64 t);
    void paintHand(QPainter& p, qint64 t);
    void paintBubbles(QPainter& p, qint64 t);
    void ensureBackground();

    QPointer<UnoController> m_controller;
    QHash<int, QPixmap> m_fanCache; // opponents' face-down fans by card count
    QSize m_fanCardSize;
    qreal m_fanDpr = 0;
    std::vector<Flight> m_flights;
    std::vector<Bubble> m_bubbles;
    std::deque<Pile> m_discard;
    std::vector<int> m_shownCounts;
    int m_hiddenArrivals = 0; // newest cards of our hand still flying in
    int m_shownColor = uno::NoColor;
    int m_shownDirection = 1;
    qint64 m_cursor = 0;       // when the next queued animation may start
    qint64 m_reverseAt = -1;
    qint64 m_colorAt = -1;     // last colour change (burst ring)
    int m_hover = -1;
    int m_hint = -1;
    int m_clickedIndex = -1;
    QPointF m_clickedPos;
    qint64 m_clickedAt = -1;
    QElapsedTimer m_clock;
    QTimer* m_timer = nullptr;
    bool m_idle = false; // nothing moves but the glow around what can be played
    int m_idleArea = 0;
    QPixmap m_background;
    quint32 m_rng = 0x2545F491u;
};

} // namespace plota
