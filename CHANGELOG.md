# Changelog

## 2.1.1 — Sound, music & a livelier Minesweeper

### Added
- **Background music** you can switch on in any game (music button or the **M** key) or in Settings. It is generated live
  in code: calm lo-fi for Minesweeper, a jazz trio for Spades and ambient pads elsewhere. It never loops exactly, cross-fades
  when you change screens and fades out while the window is minimised. Volume and a fixed style can be chosen in Settings.
  Off by default.
- **Minesweeper effects**: the board flies in, tiles pop and shatter into chips, a light sweeps over opened areas, flags
  drop in, squash and sway (and lift off when removed), and hover glows fade smoothly. Stepping on a mine gives a flash,
  shock waves, sparks and smoke, a chain reaction across the other mines and a red vignette. A win sends a green wave across
  the field, drops flags on every mine and sets off sparkles and fireworks.
- Minesweeper **pause** (button or **P**): the clock stops and the field is hidden. A running game pauses on its own when
  you switch to another window.
- Minesweeper **keyboard play**: arrows move a cursor, **Space/Enter** opens (or chords a number), **X** flags.
- Finished numbers (all mines flagged, nothing left to open) are drawn quieter so the live edge of the field stands out.

### Changed
- **New sound design.** Every effect was redesigned to be soft and warm, without sharp beeps. Opening a tile is a quiet
  wooden tap (about 7.5 dB quieter and far less bright than before). Opening an area plays a kalimba fifth that wanders
  along a pentatonic scale, and the explosion is a deep rumble with no hiss.
- New audio engine: on Windows a real-time mixer streams through its own thread, so effects overlap instead of cutting
  each other off. The sound device opens in the background, so the first sound never stalls the interface.
- Clicking a finished number no longer plays an error sound; a chord that cannot fire shows which tiles still need flags.
- Animations run on precise timers for an even 60 fps on Windows. The confetti repaints only its own pieces.

### Fixed
- The victory confetti fell at half speed on systems with a coarse timer.

## 2.1.0 — Spades & Minesweeper

### Added
- **Spades**: four-player partnership card game against three computer players (you and North vs West and East) with bidding,
  Nil, spades as trumps, bags and the 10-bag penalty, targets of 200/300/500 points and the -200 mercy rule. The AI only sees
  its own cards; Hard and Expert use Monte Carlo simulation over deals consistent with the play so far. Animated table,
  bidding panel with a hand estimate, bid and card hints, live score sheet and per-hand results. Rated with Elo.
- **Minesweeper**: Beginner, Intermediate and Expert fields, safe first click, flags, chording, flag mode and long-press,
  "No guessing" boards verified by a logic solver, solver-based hints, personal best times and a local leaderboard of records.
- New sound effects, Persian translations for everything new, and new test suites (Spades, Minesweeper, new-game UI).

### Changed
- The home page, profile and leaderboard include the new games (best times for Minesweeper, ratings for Spades).
- Leaderboard points and the overall rating count rated games only (Minesweeper keeps records instead).

### Fixed
- Starting a game where the computer plays both sides no longer reads outside the seat list (crashed on Linux/macOS).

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
