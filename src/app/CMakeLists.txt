set(PLOTA_ASSETS ${CMAKE_SOURCE_DIR}/assets)

# Everything except main() lives in a static library so the tests can drive the UI logic.
qt_add_library(plota_ui STATIC
    AppContext.h AppContext.cpp
    DemoMode.h DemoMode.cpp
    Icons.h Icons.cpp
    MainWindow.h MainWindow.cpp
    Sound.h Sound.cpp
    Theme.h Theme.cpp
    audio/Dsp.h
    audio/Mixer.h audio/Mixer.cpp
    audio/MusicSynth.h audio/MusicSynth.cpp
    audio/SfxBank.h audio/SfxBank.cpp
    cards/SpadesSession.h cards/SpadesSession.cpp
    cards/SpadesTable.h cards/SpadesTable.cpp
    cards/UnoController.h cards/UnoController.cpp
    cards/UnoTable.h cards/UnoTable.cpp
    game/Coach.h game/Coach.cpp
    game/EvalWidgets.h game/EvalWidgets.cpp
    game/GameSession.h game/GameSession.cpp
    game/MinesweeperHud.h game/MinesweeperHud.cpp
    game/MinesweeperProgress.h game/MinesweeperProgress.cpp
    game/MinesweeperSkin.h game/MinesweeperSkin.cpp
    game/MinesweeperView.h game/MinesweeperView.cpp
    game/MoveTable.h game/MoveTable.cpp
    game/BoardView.h game/BoardView.cpp
    game/boards/CheckersView.h game/boards/CheckersView.cpp
    game/boards/ChessView.h game/boards/ChessView.cpp
    game/boards/ConnectFourView.h game/boards/ConnectFourView.cpp
    game/boards/DotsView.h game/boards/DotsView.cpp
    game/boards/GomokuView.h game/boards/GomokuView.cpp
    game/boards/MancalaView.h game/boards/MancalaView.cpp
    game/boards/OthelloView.h game/boards/OthelloView.cpp
    game/boards/TicTacToeView.h game/boards/TicTacToeView.cpp
    game/boards/UltimateView.h game/boards/UltimateView.cpp
    overlays/Dialogs.h overlays/Dialogs.cpp
    overlays/GameOver.h overlays/GameOver.cpp
    overlays/GameSetup.h overlays/GameSetup.cpp
    overlays/QuickSetup.h overlays/QuickSetup.cpp
    pages/AuthPage.h pages/AuthPage.cpp
    pages/GamePage.h pages/GamePage.cpp
    pages/HomePage.h pages/HomePage.cpp
    pages/MinesweeperPage.h pages/MinesweeperPage.cpp
    pages/MinesweeperPanel.h pages/MinesweeperPanel.cpp
    pages/PlayPage.h
    pages/OnlinePage.h pages/OnlinePage.cpp
    pages/ProfilePage.h pages/ProfilePage.cpp
    pages/SettingsPage.h pages/SettingsPage.cpp
    pages/SpadesPage.h pages/SpadesPage.cpp
    pages/UnoPage.h pages/UnoPage.cpp
    widgets/CardArt.h widgets/CardArt.cpp
    widgets/CardThemePicker.h widgets/CardThemePicker.cpp
    widgets/CoachBar.h widgets/CoachBar.cpp
    widgets/Controls.h widgets/Controls.cpp
    widgets/Effects.h widgets/Effects.cpp
    widgets/GameArt.h widgets/GameArt.cpp
    widgets/LevelPicker.h widgets/LevelPicker.cpp
    widgets/TileGrid.h widgets/TileGrid.cpp
    widgets/UnoArt.h widgets/UnoArt.cpp
)
target_include_directories(plota_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(plota_ui PUBLIC plota_core Qt6::Widgets Qt6::Gui Qt6::Network)
if(WIN32)
    target_link_libraries(plota_ui PUBLIC winmm dwmapi)
endif()

qt_add_executable(PlotaGame WIN32 MACOSX_BUNDLE main.cpp)
target_link_libraries(PlotaGame PRIVATE plota_ui)

qt_add_resources(PlotaGame "plota_assets"
    PREFIX "/"
    BASE "${PLOTA_ASSETS}"
    FILES
        ${PLOTA_ASSETS}/fonts/Vazirmatn-Regular.ttf
        ${PLOTA_ASSETS}/fonts/Vazirmatn-Medium.ttf
        ${PLOTA_ASSETS}/fonts/Vazirmatn-Bold.ttf
        ${PLOTA_ASSETS}/fonts/Vazirmatn-Black.ttf
        ${PLOTA_ASSETS}/icons/plota.png
        ${PLOTA_ASSETS}/ui/chevron-down.png
)

qt_add_translations(
    TARGETS PlotaGame
    SOURCE_TARGETS PlotaGame plota_ui plota_core
    TS_FILES ${CMAKE_SOURCE_DIR}/translations/plota_fa.ts
    RESOURCE_PREFIX /i18n
    NO_GENERATE_PLURALS_TS_FILE
    LUPDATE_OPTIONS -no-obsolete -locations none
)

if(WIN32)
    string(REPLACE "." "," PLOTA_VERSION_COMMAS "${PROJECT_VERSION}.0")
    configure_file(${PLOTA_ASSETS}/windows/plota.rc.in ${CMAKE_CURRENT_BINARY_DIR}/plota.rc @ONLY)
    target_sources(PlotaGame PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/plota.rc)
endif()

if(APPLE)
    set(PLOTA_ICNS ${PLOTA_ASSETS}/icons/plota.icns)
    set_source_files_properties(${PLOTA_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(PlotaGame PRIVATE ${PLOTA_ICNS})
    set_target_properties(PlotaGame PROPERTIES
        OUTPUT_NAME Plota
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.amirmofateh.plota
        MACOSX_BUNDLE_BUNDLE_NAME Plota
        MACOSX_BUNDLE_ICON_FILE plota.icns
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
endif()

install(TARGETS PlotaGame
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(UNIX AND NOT APPLE)
    install(FILES ${PLOTA_ASSETS}/linux/plota.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES ${PLOTA_ASSETS}/icons/plota-256.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME plota.png)
endif()
