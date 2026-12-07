#pragma once

#include "GameTypes.h"

#include <functional>

class QWidget;

namespace plota {

class Overlay;

// "New game" dialogs for the games that are not two-player board games.
Overlay* openMinesweeperSetup(QWidget* host, std::function<void(int level, bool noGuess)> onStart);
Overlay* openSpadesSetup(QWidget* host, std::function<void(int level, int targetScore)> onStart);

} // namespace plota
