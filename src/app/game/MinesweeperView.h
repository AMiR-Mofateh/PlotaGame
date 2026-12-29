#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QRegion>
#include <QWidget>

#include <cstdint>
#include <utility>
#include <vector>

class QTimer;

namespace plota {

class Minesweeper;
struct MineStep;

// Animated Minesweeper field. Emits requests; the page applies them to the game and then
// tells the view what changed so it can animate: the board flies in, tiles pop and shatter,
// flags drop and sway, mines chain-explode, and a win sets off a wave of flags, sparkles
// and fireworks. Everything is drawn from cached pixmaps and a small particle system that
// only runs while something moves, so the field stays at 60 fps even on the largest boards.
class MinesweeperView : public QWidget {
    Q_OBJECT

public:
    explicit MinesweeperView(QWidget* parent = nullptr);

    void setGame(const Minesweeper* game); // not owned; resets animations and plays the intro
    void setSkin(int skin);                // MinesweeperSkin::Id
    int skin() const { return m_skin; }
    void setFlagMode(bool on) { m_flagMode = on; }
    bool flagMode() const { return m_flagMode; }
    void setInteractive(bool on) { m_interactive = on; }
    void setPaused(bool paused, const QString& text = {});
    bool isPaused() const { return m_paused; }
    void setBusy(bool busy, const QString& text = {}); // the field is being laid in the background
    bool isBusy() const { return m_busy; }

    // Chance of a mine per cell, drawn on the hidden tiles; an empty list hides the map.
    void setRiskMap(std::vector<float> risks);
    bool riskMapVisible() const { return !m_risks.empty(); }

    void animateReveal(const std::vector<int>& cells, int origin);
    void animateFlag(int cell);
    void animateUnflag(int cell);
    void animateChordFail(int cell);
    void animateLifeLost(int cell);         // a mine went off, but the game goes on
    void animateLoss(bool keepMinesHidden); // hidden while the player may still carry on
    void animateSecondChance();             // back to the moment before the last mine
    void animateWin();
    void showHint(int cell, int kind); // kind: 0 safe, 1 mine, 2 wrong flag, 3 best guess
    void showStep(const MineStep& step); // the numbers that prove something and what they prove
    void clearHint();
    bool hintVisible() const { return !m_marks.empty(); }

    // Keyboard play: a cursor that arrow keys move around the field.
    void moveCursor(int dx, int dy);
    int cursorCell() const { return m_cursor; }
    bool cursorVisible() const { return m_cursorVisible && m_cursor >= 0; }
    void hideCursor();

    QPointF pointForCell(int cell) const; // widget coordinates of a cell centre (tests, demos)
    qreal tileSize() const { return cellSize(); }
    bool isAnimating() const;
    int particleCount() const { return int(m_particles.size()); }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return { 260, 220 }; }

    static void paintMine(QPainter& p, const QPointF& c, qreal r, qreal alpha = 1.0);
    static void paintFlag(QPainter& p, const QRectF& cell, qreal scale = 1.0, int skin = 0);

signals:
    void revealRequested(int cell);
    void flagRequested(int cell);
    void chordRequested(int cell);
    void resumeRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    enum class Kind : uint8_t { Shard, Spark, Dust, Smoke, Star };
    struct Particle {
        float x = 0, y = 0;   // widget coordinates
        float vx = 0, vy = 0; // pixels per second
        float rot = 0, spin = 0;
        float size = 0;
        float age = 0;  // seconds; negative while waiting to appear
        float life = 1; // seconds
        float gravity = 0;
        float drag = 0;
        QRgb color = 0;
        Kind kind = Kind::Shard;
    };
    struct Ring {
        QPointF centre;
        float r0 = 0, r1 = 0;
        float width = 2;
        qint64 start = 0;
        int ms = 300;
        QColor color;
    };
    struct Dirty {
        QRect rect;
        qint64 until = 0;
    };
    // A highlighted cell of a hint.
    enum class MarkKind : uint8_t { Safe, Mine, WrongFlag, Guess, Source };
    struct Mark {
        int cell = -1;
        MarkKind kind = MarkKind::Safe;
    };
    static constexpr int kVariants = 4;
    struct Cache {
        qreal size = 0;
        qreal dpr = 0;
        QPixmap tile[2][kVariants];
        QPixmap tileHover;
        QPixmap tilePressed;
        QPixmap numbers[9];
        QPixmap flag;
        QPixmap mine;
        QPixmap crater;
        std::vector<QPixmap> risk; // one tile per percentage, drawn when it is needed for the first time
        QPixmap panel;
        QSize panelFor;
        QRegion area; // the field with its frame, for shapes that are not a rectangle
    };

    qreal cellSize() const;
    QRectF boardRect() const;
    QRectF cellRect(int cell) const;
    int cellAt(const QPointF& pos) const;
    qint64 now() const { return m_clock.elapsed(); }
    qreal anim() const; // animation-speed factor (0 = animations off)
    void kick(int durationMs); // repaint everything for at least this long
    void animateRegion(const QRectF& area, int durationMs); // repaint just this area meanwhile
    void startTicking();
    void tick();
    void ensureCache();
    void renderPanel();
    void updateCell(int cell, qreal margin = 2);
    void setHover(int cell);
    void updateHover(int cell);
    qreal hoverLevel(int cell, qint64 t) const;
    bool numberDone(int cell) const;
    void setMarks(std::vector<Mark> marks);
    QRect marksRect() const;
    void paintMarks(QPainter& p, qint64 t);
    const QPixmap& riskTile(float risk);
    void paintCover(QPainter& p, const QString& title, const QString& detail);

    void spawn(const Particle& particle);
    void spawnShards(const QRectF& cell, int count, float delay);
    void spawnSparks(const QPointF& at, int count, float speed, float delay, float life, bool colourful);
    void spawnDust(const QPointF& at, int count, float delay);
    void spawnSmoke(const QPointF& at, int count);
    void addRing(const QPointF& centre, float r0, float r1, float width, qint64 start, int ms, const QColor& color);
    void stepParticles(float dt);
    void paintParticles(QPainter& p);

    const Minesweeper* m_game = nullptr;
    int m_skin = 0;
    std::vector<qint64> m_revealAt; // animation start per cell, -1 = none
    std::vector<qint64> m_flagAt;
    std::vector<qint64> m_unflagAt;
    std::vector<qint64> m_mineAt; // loss cascade start per mine
    std::vector<uint8_t> m_userFlag; // flags the player placed (the rest appear on a win)
    std::vector<float> m_risks;
    std::vector<Particle> m_particles;
    QRect m_particleBounds;
    std::vector<Ring> m_rings;
    std::vector<Dirty> m_dirty;
    std::vector<std::pair<int, qint64>> m_hoverTrail; // tiles whose hover glow is fading out
    qint64 m_introAt = -1;
    qint64 m_lossAt = -1;
    qint64 m_shakeAt = -1;
    qreal m_shakePower = 1.0;
    qint64 m_winAt = -1;
    qint64 m_lastTick = 0;
    int m_chordFailCell = -1;
    qint64 m_chordFailAt = -1;
    int m_hover = -1;
    qint64 m_hoverAt = -1;
    int m_pressed = -1;
    bool m_chordPress = false;
    bool m_flagMode = false;
    bool m_interactive = true;
    bool m_longPressFired = false;
    bool m_minesHidden = false; // lost, but the other mines are still a secret
    bool m_paused = false;
    QString m_pauseText;
    bool m_busy = false;
    qint64 m_busyAt = 0;
    QString m_busyText;
    int m_cursor = -1;
    bool m_cursorVisible = false;
    std::vector<Mark> m_marks;
    qint64 m_hintAt = 0;
    uint32_t m_rng = 0x9E3779B9u;
    QTimer* m_timer = nullptr;
    QTimer* m_longPress = nullptr;
    QElapsedTimer m_clock;
    Cache m_cache;

    float random01();
    float randomRange(float lo, float hi) { return lo + (hi - lo) * random01(); }
};

} // namespace plota
