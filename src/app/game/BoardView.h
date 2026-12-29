#pragma once

#include "GameTypes.h"
#include "IGame.h"
#include "Sound.h"

#include <QElapsedTimer>
#include <QPixmap>
#include <QWidget>

#include <memory>

class QTimer;
class QVariantAnimation;

namespace plota {

class GameSession;

// Base class of every board widget. Renders the session's current position and
// overlays a short animation for the last move. Handles sizing, a cached static
// layer, move hints and the interaction gate (only when a local human may move).
class BoardView : public QWidget {
    Q_OBJECT

public:
    explicit BoardView(QWidget* parent = nullptr);
    ~BoardView() override;

    void setSession(GameSession* session);
    GameSession* session() const { return m_session; }
    void setPerspective(int seat);
    int perspective() const { return m_perspective; }
    void showHint(const Move& m);

    QRectF boardGeometry() const { return boardRect(); } // the board inside this widget

    // Widget coordinates a player clicks to make `m` (the origin square when `origin` is true).
    // Used by the input tests; also handy for tutorials / demos.
    virtual QPointF pointForMove(const Move& m, bool origin) const = 0;

    QSize sizeHint() const override { return { 640, 640 }; }
    QSize minimumSizeHint() const override { return { 300, 300 }; }

protected:
    const IGame& game() const;
    bool canInteract() const;
    bool showLegal() const;
    void submit(const Move& m);

    virtual qreal boardAspect() const { return 1.0; }
    QRectF boardRect() const;

    // Animation of the last move: progress() goes 0 -> 1.
    void startAnimation(int baseDurationMs);
    qreal progress() const { return m_progress; }
    bool isAnimating() const;
    qreal timeSec() const; // monotonically increasing, for pulsing effects
    void setAmbient(bool on); // keep repainting (~30 fps) for pulsing effects

    virtual void onMove(const Move& m, int seat, const IGame& before) = 0;
    virtual void onReset() {}
    virtual Sfx moveSound(const Move& m, const IGame& before) const;
    virtual void paintStatic(QPainter& p, const QRectF& board);
    virtual void paintBoard(QPainter& p) = 0;
    void invalidateCache();

    Move hint() const;
    qreal hintPulse() const;

    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

    GameSession* m_session = nullptr;
    int m_perspective = 0;
    Move m_lastMove;
    int m_lastSeat = -1;

private:
    void handleMove(const Move& m, int seat, std::shared_ptr<const IGame> before);
    void handleReset();

    QVariantAnimation* m_anim = nullptr;
    qreal m_progress = 1.0;
    QPixmap m_cache;
    bool m_cacheValid = false;
    Move m_hint;
    QElapsedTimer m_hintClock;
    QElapsedTimer m_clock;
    QTimer* m_ambient = nullptr;
    int m_ambientUsers = 0;
};

// Shared painting helpers for board views.
namespace boardpaint {
void disc(QPainter& p, const QPointF& c, qreal r, const QColor& base, qreal alpha = 1.0);
void stone(QPainter& p, const QPointF& c, qreal r, bool black, qreal alpha = 1.0);
void softShadow(QPainter& p, const QPointF& c, qreal r, qreal alpha = 1.0);
void glowRing(QPainter& p, const QPointF& c, qreal r, const QColor& color, qreal strength);
qreal easeOutCubic(qreal t);
qreal easeOutBack(qreal t);
qreal easeOutBounce(qreal t);
qreal easeInOut(qreal t);
} // namespace boardpaint

BoardView* createBoardView(GameKind kind, QWidget* parent = nullptr);

} // namespace plota
