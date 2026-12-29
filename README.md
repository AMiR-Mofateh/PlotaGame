<div align="center">

<img src="assets/icons/plota.png" width="112" alt="Plota logo">

# Plota

**Classic board & card games, reimagined.**
Twelve polished games — nine board games, UNO for up to eight players, the card game Spades and a Minesweeper with a
campaign of 60 stages — computer opponents on five levels, a coach that explains your mistakes, local two-player matches
and real-time multiplayer over the network, built with modern C++20 and Qt 6.

[![Build](https://github.com/AMiR-Mofateh/PlotaGame/actions/workflows/build.yml/badge.svg)](https://github.com/AMiR-Mofateh/PlotaGame/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/AMiR-Mofateh/PlotaGame?color=8b5cf6&label=release)](https://github.com/AMiR-Mofateh/PlotaGame/releases/latest)
![C++20](https://img.shields.io/badge/C%2B%2B-20-06b6d4)
![Qt 6.8](https://img.shields.io/badge/Qt-6.8-41cd52)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-334155)

[**Download**](#download) · [Features](#features) · [Screenshots](#screenshots) · [Build from source](#build-from-source) · [Architecture](#architecture) · [فارسی](README.fa.md)

<img src="docs/screenshots/home.png" width="900" alt="Plota game library">

</div>

---

## Download

Grab the latest version from the **[Releases page](https://github.com/AMiR-Mofateh/PlotaGame/releases/latest)**:

| Platform | File | Notes |
|---|---|---|
| **Windows 10/11 (x64)** | `Plota-<version>-Windows-x64-Setup.exe` | Recommended. Installs per-user (no admin needed), adds Start-menu shortcuts and an uninstaller. |
| Windows (portable) | `Plota-<version>-Windows-x64-Portable.zip` | Unzip anywhere and run `PlotaGame.exe`. |

Since 2.3, releases are made for Windows. On Linux and macOS you can [build from source](#build-from-source); the last
ready-made packages for them are in [version 2.2.0](https://github.com/AMiR-Mofateh/PlotaGame/releases/tag/v2.2.0).

> **Windows SmartScreen** may warn because the installer is not code-signed: click *More info → Run anyway*.
> When you host a LAN game for the first time, allow Plota through the Windows Firewall.

## Features

### 🎲 Twelve complete games

| Game | Rules | Computer players |
|---|---|---|
| 💣 **Minesweeper** *(rebuilt in 2.3)* | **Stages:** 60 fields in six worlds (meadow, dunes, arctic, ocean, volcano, midnight), special shapes, three lives, up to three stars each. **Field of the day:** the same for everybody, harder towards the end of the week. **Classic:** Beginner 9×9 to Nightmare 30×24 with 175 mines, or your own size; as *Luck*, *Fair*, *Tricky* or *Fiendish* field. Flags, quick flags, chording, pause, keyboard play, second chance, 3BV/s. | A logic solver (single numbers, pairs, chains of numbers, mine count) guarantees that every stage, daily field and *Fair/Tricky/Fiendish* field can be cleared **without guessing**. It also **explains hints** with the numbers that prove them and computes the exact **risk** of every tile. |
| 🔲 **Ultimate Tic-Tac-Toe** *(new in 2.3)* | Nine boards in one: your cell decides on which board the opponent must play. Three boards in a row win. | Principal variation search over both layers of the game. |
| 🃏 **UNO** *(2.2)* | 2-8 players, official rules and the full 108-card deck: numbers, Skip, Reverse, Draw Two, Wild and Wild Draw Four (only without a card of the colour in play), draw-and-play, the **UNO call** and catching (+2), reshuffles, blocked rounds, scoring to 200/500 points or one round, optional +2/+4 **stacking**. **Online tables for up to eight players** with computer players filling free seats. | Computer players that only see their own hand: save Wild cards, stay in their colours, punish a player about to go out and track the colours the next player lacks. *Expert* and *Master* play out many possible deals before they decide. |
| ♟️ **Chess** | Full FIDE rules: castling, en passant, promotion, check, checkmate, stalemate, threefold repetition, fifty-move rule, insufficient material. SAN move list. | Bitboard engine with an opening book (names included), principal variation search, null move, late move reductions, static exchange evaluation, repetition detection and several threads. Move generator verified with **perft** on reference positions. |
| 🔴 **Connect Four** | 7×6, gravity drop, four in a row. | Exact solver from move 12 on (*Expert*); *Master* adds a perfect opening book and solves the game right after it. |
| ⚫ **Othello / Reversi** | Outflanking, automatic passes, disc count. | Evaluation fitted to thousands of self-play games, exact endgames (the last 12 to 21 squares, depending on the level). |
| 👑 **Checkers** (English draughts) | Mandatory captures, multi-jumps, crowning, no-progress draw. | Bitboards, evaluation fitted to self-play, deep search with multi-jumps. |
| ⚪ **Gomoku** | 15×15 freestyle, five in a row. | Incremental threat windows and a search for winning chains of fours. |
| ✏️ **Dots & Boxes** | 5×5 boxes, extra turn on completion. | Monte Carlo tree search in the opening, then exact chain theory with double-dealing. |
| 🫘 **Mancala** (Kalah) | 6 pits × 4 seeds, store bonus turns, captures, end sweep. | Deep search with an evaluation fitted to self-play. |
| ❌ **Tic-Tac-Toe** | The classic. | Perfect play from *Hard* up. |
| ♠️ **Spades** *(2.1)* | Four players in two partnerships, bidding with **Nil**, spades as trumps (no spade leads until broken), 10/trick contracts, bags with the 10-bag penalty, play to 200/300/500, −200 mercy rule. | Three computer players that only see their own cards: from *Hard* up they play by **Monte Carlo simulation** over deals that fit the bids and everything seen so far; *Expert* and *Master* also simulate their bids and solve the last tricks exactly. |

### 🤖 Play your way
- **vs Computer** with five levels — *Easy, Medium, Hard, Expert, Master* — running in the background so the UI never freezes. Plota remembers which levels you have beaten and suggests the next one from your recent results.
- **Coach** *(2.3)*: in board games against the computer a bar shows your winning chances, every move gets a comment, and before a big mistake Plota asks if you are sure (these games are not rated).
- **Game analysis** *(2.3)*: look through any finished game with a curve of the winning chances, marks for mistakes, the better move and an accuracy for both players.
- **UNO** against up to seven computer players, or at an **online table** with friends (and computer players in the empty seats). Every player only sees their own hand; the server deals and checks every card.
- **Spades** with a computer partner against two computer opponents, a bidding panel with your hand's trick estimate, a live score sheet and hand-by-hand results.
- **Minesweeper** solo: collect stars in the campaign, keep your daily streak, or chase best times and the local records. Hint **H**, risk map **R**, pause **P**, keyboard play with the arrows, **Space** and **X**.
- **Two players** on one device (hot-seat).
- **Online over LAN / internet** with an authoritative server, UNO tables for 2-8 players, automatic LAN discovery, lobby, rooms, chat, draw offers, rematches and clocks.
- Optional **time controls** (1 min, 3+2, 5 min, 10 min), **hints**, **undo** and legal-move highlighting, and tips to win for every game.

### 👤 Accounts, ratings & stats
- Local accounts with **salted PBKDF2-SHA256** password hashes, a one-time **recovery code** for password resets and *remember me* sessions.
- **Elo ratings** per game, win/draw/loss statistics, streaks, full match history and a **leaderboard** of everyone who plays on the computer.

### ✨ A real desktop app
- Playing cards with proper pip layouts, illustrated court cards and four **card styles** (Classic, Royal, Midnight, Four colour).
- Hand-crafted dark UI with smooth 60 fps animations: dropping discs, flipping Othello discs, sliding chess pieces, sowing Mancala seeds, dealt, flying and flipping cards, Minesweeper tiles that pop and shatter, mines that chain-explode, fireworks and confetti on victory.
- **English and Persian (فارسی)** interface with right-to-left layout and the Vazirmatn font.
- **Sound and music made in code** (no audio files): soft synthesised effects mixed in real time, plus optional **background music generated live**: lo-fi for Minesweeper, a jazz trio for Spades, ambient everywhere else. Toggle it with **M**.
- **Full screen** (F11), a slim sidebar while you play, six backgrounds, high-DPI aware, native dark title bar on Windows 11.
- Proper **installer** and portable build produced by CI for every release.

## Screenshots

| | |
|---|---|
| <img src="docs/screenshots/minesweeper-stage.png" alt="Minesweeper campaign stage"> | <img src="docs/screenshots/minesweeper-hint.png" alt="Explained hint"> |
| <img src="docs/screenshots/minesweeper-risk.png" alt="Risk map"> | <img src="docs/screenshots/minesweeper-daily.png" alt="Field of the day"> |
| <img src="docs/screenshots/coach.png" alt="The coach asks before a mistake"> | <img src="docs/screenshots/analysis.png" alt="Game analysis"> |
| <img src="docs/screenshots/ultimate.png" alt="Ultimate Tic-Tac-Toe"> | <img src="docs/screenshots/minesweeper.png" alt="Classic Minesweeper"> |
| <img src="docs/screenshots/uno.png" alt="UNO"> | <img src="docs/screenshots/uno-online.png" alt="UNO online"> |
| <img src="docs/screenshots/uno-lobby.png" alt="UNO table in the online lobby"> | <img src="docs/screenshots/uno-setup.png" alt="UNO setup"> |
| <img src="docs/screenshots/spades.png" alt="Spades"> | <img src="docs/screenshots/minesweeper-stars.png" alt="Three stars"> |
| <img src="docs/screenshots/minesweeper-boom.png" alt="Minesweeper explosion and chain reaction"> | <img src="docs/screenshots/minesweeper-win.png" alt="Minesweeper victory wave and fireworks"> |
| <img src="docs/screenshots/spades-bid.png" alt="Spades bidding"> | <img src="docs/screenshots/spades-summary.png" alt="Spades hand results"> |
| <img src="docs/screenshots/chess.png" alt="Chess"> | <img src="docs/screenshots/connect-four.png" alt="Connect Four"> |
| <img src="docs/screenshots/othello.png" alt="Othello"> | <img src="docs/screenshots/checkers.png" alt="Checkers"> |
| <img src="docs/screenshots/gomoku.png" alt="Gomoku"> | <img src="docs/screenshots/dots-and-boxes.png" alt="Dots and Boxes"> |
| <img src="docs/screenshots/mancala.png" alt="Mancala"> | <img src="docs/screenshots/tic-tac-toe.png" alt="Tic-Tac-Toe"> |
| <img src="docs/screenshots/new-game.png" alt="New game dialog"> | <img src="docs/screenshots/victory.png" alt="Victory"> |
| <img src="docs/screenshots/profile.png" alt="Profile"> | <img src="docs/screenshots/leaderboard.png" alt="Leaderboard"> |
| <img src="docs/screenshots/online.png" alt="Online"> | <img src="docs/screenshots/settings.png" alt="Settings with card styles and music options"> |
| <img src="docs/screenshots/fa-home.png" alt="Persian interface"> | <img src="docs/screenshots/fa-uno.png" alt="UNO in Persian"> |

## Playing online

1. One player opens **Play online → Host a game server** (default port `45454`).
2. Everyone else on the same network sees the server under *Join a game* (UDP discovery on port `45455`) or connects to `host-ip:45454`.
3. Create a room (game, clock, side) — the first player to join starts the match.
4. **UNO tables:** choose UNO, the number of seats (2-8), the target and stacking, and click *Create table*. Friends join
   from *Open rooms*; the host can add computer players to free seats and starts the game. Hands stay hidden (each
   client only receives its own cards), turns last at most 30 seconds, and a player who leaves is replaced by a computer
   player.

The server validates every move with the same rules engine the clients use, keeps the clocks and decides results,
so a modified client cannot cheat. For matches over the internet, forward TCP port `45454` on the host's router or use a
virtual-LAN tool. A headless dedicated server is also included:

```bash
plota-server --port 45454 --name "My Plota server"   # add --no-lan to disable LAN announcements
```

The wire protocol is documented in [docs/PROTOCOL.md](docs/PROTOCOL.md).

## Build from source

Requirements: **CMake ≥ 3.21**, a **C++20** compiler (MinGW 13 / MSVC 2022 / GCC 11+ / Clang 14+) and **Qt ≥ 6.5**
(modules: Core, Gui, Widgets, Network, LinguistTools; Test for the unit tests).

```bash
git clone https://github.com/AMiR-Mofateh/PlotaGame.git
cd PlotaGame
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/<compiler>
cmake --build build --parallel
ctest --test-dir build --output-on-failure      # 12 suites: rules, AI, accounts, network, UI flows and an end-to-end self-test
./build/PlotaGame                                # or build\PlotaGame.exe on Windows
```

Packaging helpers:

- `scripts/deploy-windows.ps1 -BuildDir build -OutDir dist/Plota` — collects all DLLs/plugins with `windeployqt` and runs a self-test from the result.
- `installer/windows/Plota.iss` — Inno Setup 6 script for the installer.
- `.github/workflows/build.yml` — CI that builds, tests and packages Windows and publishes a GitHub release for every `v*` tag (Linux and macOS packages can be built by starting the workflow by hand).

Useful command-line options: `--lang fa|en`, `--data-dir <dir>`, `--smoke-test`, `--screenshots <dir>` (with `--only <groups>`
and `--size 1280x800`), `--render-audio <dir>` (writes every sound effect and a sample of each music style as WAV files).

## Architecture

```mermaid
flowchart LR
    subgraph core["plota_core · Qt Core + Network"]
        rules["Rules engines<br/>(9 board games, value types)"]
        extra["Spades engine + Monte Carlo AI<br/>UNO engine + AI + table director<br/>Minesweeper engine, stages + logic solver"]
        ai["Generic searcher (templates)<br/>PVS · table · threads"]
        accounts["UserStore<br/>PBKDF2 · Elo · history"]
        server["GameServer<br/>rooms · clocks · validation"]
        client["GameClient"]
        lan["LanBrowser<br/>(UDP discovery)"]
        ai --> rules
        server --> rules
    end
    subgraph ui["plota_ui · Qt Widgets"]
        session["GameSession<br/>turns · AI threads · clocks · undo"]
        coach["Coach · GameReview"]
        coach --> session
        boards["Animated board views"]
        pages["Pages & overlays"]
        cardui["Spades & UNO tables<br/>Minesweeper view + particles"]
        audio["Sound engine<br/>synth · mixer · generative music"]
        pages --> cardui
        pages --> audio
        cardui --> extra
        boards --> session
        pages --> session
        session --> rules
        session --> ai
    end
    app["PlotaGame"] --> ui
    dedicated["plota-server"] --> server
    client <-->|"JSON lines over TCP"| server
    pages --> client
    pages --> accounts
```

```
src/
├── core/            rules, AI, accounts and networking (no GUI dependency)
│   ├── games/       Chess (with Openings), Checkers, ConnectFour, DotsAndBoxes, Gomoku, Mancala, Othello, TicTacToe,
│   │                UltimateTicTacToe, Spades (cards, scoring, Monte Carlo AI), UNO (rules, AI, UnoDirector),
│   │                Minesweeper (fields, MinesweeperSolver, MinesweeperStages)
│   ├── accounts/    UserStore (JSON, PBKDF2, recovery codes, sessions, Elo)
│   ├── net/         Protocol, GameServer, GameClient, LanDiscovery
│   └── Search.h     principal variation search: iterative deepening, shared table, reductions, threads
├── app/             the desktop application (Qt Widgets)
│   ├── audio/       effect synthesis, generative music, real-time mixer and output thread
│   ├── game/        GameSession, Coach + GameReview, one animated BoardView per game, MinesweeperView
│   ├── cards/       Spades and UNO sessions (local and online) with their animated tables
│   ├── pages/       Auth, Home, Game, Minesweeper, Spades, UNO, Online, Profile/Leaderboard, Settings
│   ├── overlays/    in-window dialogs (new game, game over, rules, confirmations)
│   └── widgets/     custom controls, effects, game and card art (playing-card styles, UNO cards)
└── server/          plota-server (headless dedicated server)
tests/               Qt Test suites (games, Spades, UNO, Minesweeper, audio, accounts, network, session, online and new-game UI)
```

Every game is a small value type (`generate / play / status / evaluate / hash`), so one templated searcher drives
nearly all computer players, the coach and the analysis use the same code, the network server re-uses the exact same rules to validate moves, and replays
are just lists of encoded moves.

## History

Plota started as the Term 1 *Advanced Programming* project by **AmirMohammad Mofateh** (client) and
**Mahdi Habibi** (server), with Connect Four and Othello. Version 2.0 is a complete rewrite: a new architecture,
six new games, AI opponents, a working client-server multiplayer mode, secure accounts, Persian localisation,
automated tests and installable releases. The original code is preserved in the Git history (`ui-development` up to
commit `e17f876`, and the `Server` branch).

## Credits

- Original project: AmirMohammad Mofateh & Mahdi Habibi.
- [Qt](https://www.qt.io/) (LGPLv3) · [Vazirmatn](https://github.com/rastikerdar/vazirmatn) font by Saber Rastikerdar (OFL 1.1).
- See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licence details.
