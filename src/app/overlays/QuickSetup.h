#pragma once

#include "GameTypes.h"
#include "pages/MinesweeperPage.h"

#include <functional>

class QWidget;

namespace plota {

class Overlay;

// "New game" dialogs for the games that are not two-player board games.
Overlay* openMinesweeperSetup(QWidget* host, std::function<void(MinesweeperPage::Mode mode)> onStart);
Overlay* openSpadesSetup(QWidget* host, std::function<void(int level, int targetScore)> onStart);
// UNO against computer players; `onOnline` opens the online lobby instead.
Overlay* openUnoSetup(QWidget* host, std::function<void(int opponents, int level, int targetScore, bool stacking)> onStart,
                      std::function<void()> onOnline);

} // namespace plota
