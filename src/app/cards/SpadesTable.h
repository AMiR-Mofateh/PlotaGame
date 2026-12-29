#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QPointer>
#include <QWidget>

#include <array>
#include <vector>

class QTimer;

namespace plota {

class SpadesSession;

// The card table: four seats, the human's fanned hand, the current trick and all the
// animations (dealing, card flights, trick collection, bid bubbles, turn indicator).
class SpadesTable : public QWidget {
    Q_OBJECT

public:
    explicit SpadesTable(QWidget* parent = nullptr);

    void setSession(SpadesSession* session);
    void showHintCard(int card);
    QPointF pointForCard(int card) const; // centre of a card in the human's hand (tests)
    QRectF handArea() const;              // where the human's hand is drawn
    QRectF badgeRect(int player) const;   // name / bid badge of a seat

    QSize sizeHint() const override { return { 900, 620 }; }
    QSize minimumSizeHint() const override { return { 560, 420 }; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Placed {
        int card;
        QPointF center;
        qreal angle;
    };
    struct TrickCard {
        int card = -1;
        QPointF from;
        qreal fromAngle = 0;
        qreal fromScale = 1;
        qint64 start = 0;
        bool flip = false; // starts face down (computer players)
    };
    struct Bubble {
        QString text;
        qint64 start = -1;
    };

    qint64 now() const { return m_clock.elapsed(); }
    void animate(int ms); // full frames for this long
    void tick();
    QSizeF cardSize() const;
    int visual(int player) const; // 0 bottom, 1 left, 2 top, 3 right
    QPointF anchor(int player) const;
    QPointF slot(int player) const;
    qreal slotAngle(int player) const;
    std::vector<Placed> handLayout() const;
    std::vector<Placed> layoutFor(uint64_t mask) const;
    QRectF layoutBounds(const std::vector<Placed>& layout) const;
    int cardAt(const QPointF& pos) const;
    void ensureBackground();
    const QPixmap& opponentFan(int count); // cached backs of a hand, upright
    void paintSeat(QPainter& p, int player);
    void paintOpponentHand(QPainter& p, int player, int count);
    void paintCardAt(QPainter& p, int card, const QPointF& center, qreal angle, qreal scale, bool faceUp, qreal opacity = 1.0);

    void onDealt();
    void onBid(int player, int bid);
    void onCard(int player, int card);
    void onTrickDone(int winner);

    QPointer<SpadesSession> m_session;
    std::array<TrickCard, 4> m_trick;
    std::vector<int> m_trickOrder;
    qint64 m_collectStart = -1;
    int m_collectWinner = -1;
    qint64 m_dealStart = -1;
    std::array<Bubble, 4> m_bubbles;
    int m_hover = -1;
    int m_hintCard = -1;
    qint64 m_hintStart = 0;
    qint64 m_animateUntil = 0;
    QElapsedTimer m_clock;
    QTimer* m_timer = nullptr;
    bool m_idle = false; // nothing moves but the glow of the seat to play and of a hinted card
    bool m_hintFrame = false;
    QPixmap m_background;
    std::array<QPixmap, 14> m_fans;
    QSize m_fanCard;
    qreal m_fanDpr = 0;
};

} // namespace plota
