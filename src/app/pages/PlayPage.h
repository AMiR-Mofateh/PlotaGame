#pragma once

#include <QWidget>

namespace plota {

// A page that hosts a match (board games, Minesweeper, Spades). The main window asks it
// before navigating away so an unfinished game can be confirmed or resigned properly.
class PlayPage : public QWidget {
    Q_OBJECT

public:
    using QWidget::QWidget;

    virtual bool isMatchInProgress() const = 0;
    virtual void requestExit() = 0;  // may ask for confirmation, then emits exitRequested()
    virtual void closeSession() = 0; // abandon silently (e.g. on sign-out)

signals:
    void exitRequested(bool toLobby);
};

} // namespace plota
