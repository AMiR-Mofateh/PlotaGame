add_library(plota_core STATIC
    GameTypes.h
    Search.h Search.cpp
    IGame.h IGame.cpp
    GameInfo.h GameInfo.cpp
    games/TicTacToe.h games/TicTacToe.cpp
    games/UltimateTicTacToe.h games/UltimateTicTacToe.cpp
    games/ConnectFour.h games/ConnectFour.cpp games/ConnectFourBook.cpp
    games/Othello.h games/Othello.cpp
    games/Gomoku.h games/Gomoku.cpp
    games/Checkers.h games/Checkers.cpp
    games/Chess.h games/Chess.cpp games/Openings.cpp
    games/DotsAndBoxes.h games/DotsAndBoxes.cpp
    games/Mancala.h games/Mancala.cpp
    games/Minesweeper.h games/Minesweeper.cpp
    games/MinesweeperSolver.h games/MinesweeperSolver.cpp
    games/MinesweeperStages.h games/MinesweeperStages.cpp
    games/Spades.h games/Spades.cpp
    games/Uno.h games/Uno.cpp
    games/UnoDirector.h games/UnoDirector.cpp
    accounts/UserStore.h accounts/UserStore.cpp
    net/Protocol.h net/Protocol.cpp
    net/GameServer.h net/GameServer.cpp
    net/GameClient.h net/GameClient.cpp
    net/LanDiscovery.h net/LanDiscovery.cpp
)

target_include_directories(plota_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(plota_core PUBLIC Qt6::Core Qt6::Network)
target_compile_definitions(plota_core PUBLIC PLOTA_VERSION="${PLOTA_VERSION}")
