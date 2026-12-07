# Changelog

## 2.0.0 — complete rewrite

### Added
- Six new games: Chess, Checkers, Gomoku, Dots & Boxes, Mancala and Tic-Tac-Toe (Connect Four and Othello rewritten).
- AI opponents with four difficulty levels for every game (generic alpha-beta searcher, per-game evaluation, Dots & Boxes endgame solver).
- Client-server multiplayer: in-app hosting, dedicated `plota-server`, LAN discovery, lobby, rooms, chat, draw offers, rematches, server-side clocks and move validation.
- Local two-player mode, time controls, hints, undo, legal-move hints and replays of finished games.
- Accounts with salted PBKDF2-SHA256 hashes, recovery codes, remember-me sessions, Elo ratings, statistics, match history and leaderboard.
- New animated UI (dark theme, in-window dialogs, toasts, confetti), synthesised sound effects, English and Persian (RTL) interface.
- Windows installer, portable ZIP, Linux AppImage and macOS DMG built by GitHub Actions; unit, integration and UI tests.

### Fixed (compared with the Term 1 version)
- Crashes caused by pointers into a `QList` of users that were invalidated when a new user registered.
- User data written next to the executable (fails when installed under *Program Files*); now stored in the per-user application data folder with atomic saves.
- Unsalted SHA-256 password hashes and password reset by phone number only.
- Game results recorded with a fixed colour/opponent; Othello passes and game end handled inconsistently.
- The advertised client-server mode and timed turns were not implemented.

## 1.0 — Term 1 project
- Qt Widgets client with login / sign-up, Connect Four and Othello (local play) and a basic login server.
