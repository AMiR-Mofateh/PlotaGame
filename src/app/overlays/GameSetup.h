#pragma once

#include "game/GameSession.h"
#include "widgets/Effects.h"

class QLineEdit;
class QLabel;
class QPushButton;

namespace plota {

class SegmentedControl;

// "New game" dialog: mode (AI / local / online), difficulty, side and clock.
class GameSetupOverlay : public Overlay {
    Q_OBJECT

public:
    GameSetupOverlay(QWidget* host, GameKind kind);

signals:
    void startRequested(const plota::SessionConfig& config);
    void onlineRequested(plota::GameKind kind);
    void rulesRequested(plota::GameKind kind);

private:
    void updateVisibility();
    void accept();
    QString settingsKey(const char* name) const;

    GameKind m_kind;
    SegmentedControl* m_mode = nullptr;
    SegmentedControl* m_level = nullptr;
    SegmentedControl* m_side = nullptr;
    SegmentedControl* m_clock = nullptr;
    QWidget* m_levelRow = nullptr;
    QWidget* m_sideRow = nullptr;
    QWidget* m_nameRow = nullptr;
    QWidget* m_clockRow = nullptr;
    QLineEdit* m_player2 = nullptr;
    QPushButton* m_start = nullptr;
    QLabel* m_onlineNote = nullptr;
};

SessionConfig makeSessionConfig(GameKind kind, MatchMode mode, int aiLevel, int side, qint64 baseMs, qint64 incMs,
                                const QString& player2Name = {});

} // namespace plota
