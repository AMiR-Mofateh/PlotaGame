#pragma once

#include "GameTypes.h"
#include "game/GameSession.h"

#include <QMainWindow>
#include <QMap>

class QBoxLayout;
class QButtonGroup;
class QFrame;
class QLabel;
class QPushButton;

namespace plota {

class AuthPage;
class AvatarWidget;
class FadeStack;
class GameClient;
class GamePage;
class HomePage;
class LeaderboardPage;
class MinesweeperPage;
class OnlinePage;
class PlayPage;
class ProfilePage;
class SettingsPage;
class SpadesPage;
class UnoPage;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    enum class Page { Home, Online, Profile, Leaderboard, Settings, Game, Minesweeper, Spades, Uno };

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    QWidget* host() const;
    void navigate(Page page);
    void startGame(const SessionConfig& config);
    void openSetup(GameKind kind);
    void rebuildUi();

    GamePage* gamePage() const { return m_game; }
    MinesweeperPage* minesweeperPage() const { return m_mines; }
    SpadesPage* spadesPage() const { return m_spades; }
    UnoPage* unoPage() const { return m_uno; }
    void startMinesweeper(int level, bool noGuess);
    void startSpades(int level, int targetScore);
    void startUno(int opponents, int level, int targetScore, bool stacking);
    GameClient* client() const { return m_client; }
    OnlinePage* onlinePage() const { return m_online; }
    Page currentPage() const { return m_current; }
    // Full screen without the navigation bar while a game is open (F11).
    void setImmersive(bool on);
    bool isImmersive() const { return m_immersive; }

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    QWidget* buildShell();
    void onUserChanged();
    void updateUserChip();
    void applyDarkTitleBar();
    PlayPage* playPage(Page page) const;
    void leavePlayPage(bool toLobby);
    void setRail(bool on); // slim sidebar with icons only, so the board gets the room
    void toggleFullScreen();
    void updateBackdrop();

    class Backdrop;
    Backdrop* m_root = nullptr;
    FadeStack* m_top = nullptr;
    AuthPage* m_auth = nullptr;
    QWidget* m_shell = nullptr;
    FadeStack* m_pages = nullptr;
    QFrame* m_sidebar = nullptr;
    QFrame* m_chip = nullptr; // the signed-in player at the bottom of the sidebar
    QList<QWidget*> m_railHidden; // texts that do not fit into the slim sidebar
    bool m_rail = false;
    bool m_immersive = false;
    bool m_wasMaximized = false;
    QButtonGroup* m_navGroup = nullptr;
    QMap<Page, QPushButton*> m_nav;
    HomePage* m_home = nullptr;
    OnlinePage* m_online = nullptr;
    ProfilePage* m_profile = nullptr;
    LeaderboardPage* m_leaderboard = nullptr;
    SettingsPage* m_settings = nullptr;
    GamePage* m_game = nullptr;
    MinesweeperPage* m_mines = nullptr;
    SpadesPage* m_spades = nullptr;
    UnoPage* m_uno = nullptr;
    AvatarWidget* m_chipAvatar = nullptr;
    QLabel* m_chipName = nullptr;
    QLabel* m_chipSub = nullptr;
    GameClient* m_client = nullptr;
    Page m_current = Page::Home;
    Page m_pending = Page::Home;
    bool m_titleBarStyled = false;
};

// Installs the translators for `code` ("en" / "fa") and the matching layout direction.
void applyLanguage(const QString& code);

} // namespace plota
