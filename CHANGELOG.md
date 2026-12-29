# Changelog

## 2.3.0 - Harder games, a coach, and a new Minesweeper

From this version on, releases are made for Windows. The code still builds on Linux and macOS.

### Added
- **A fifth level, Master**, above Expert in every game: more thinking time, several processor cores and exact endgames. In
  Connect Four it plays from a perfect opening book and an exact solver.
- **Ultimate Tic-Tac-Toe**: nine boards in one, where your cell decides on which board your opponent must play. Against
  the computer, for two players or online.
- **Minesweeper campaign**: 60 stages in six worlds with their own look, special shapes (heart, skull, crown, ring ...),
  three lives and up to three stars per stage. Every stage can be solved by logic alone.
- **Field of the day**: the same field for everybody, harder towards the end of the week, with a streak and seven days to
  catch up.
- **Classic Minesweeper** has two new sizes (Master 30x20 with 130 mines, Nightmare 30x24 with 175), a custom size and four
  kinds of fields: Luck, Fair, Tricky (now and then several numbers have to be combined) and Fiendish (long chains of
  reasoning). The last three never need a guess.
- Minesweeper help: **explained hints** that mark the numbers and say why a tile is safe or a mine, a **risk map** with the
  exact chance of a mine on every tile, **quick flags** (click a number to flag its obvious mines), a **second chance** after
  a mine, and an honest verdict after a loss (bad luck, or was there a safe tile?). Six field designs.
- **Coach** for board games against the computer: a bar with your winning chances, a comment on every move, and a question
  before a big mistake is played. Such games are not rated.
- **Game analysis**: every finished game can be looked through move by move with a curve of the winning chances, marks for
  mistakes, the better move, and an accuracy for both players. Chess games show the name of the opening.
- **Level suggestions** from your recent results, badges for every level you have beaten, and three suggestions on the
  home page (field of the day, next stage, next match).
- Tips to win for every game, next to the board and in "How to play".
- **Full screen** (F11), a slim sidebar while you play, a side panel that can be hidden, and six backgrounds.

### Changed
- **The computer players were reworked and play stronger** on every level from Easy to Expert; the release notes list how
  they scored against version 2.2. Easy still slips up on purpose, like a beginner.
- Hints in the board games and card games now come from the strongest level.
- Moves in the list next to the board can be clicked in a replay; replays run from left to right in Persian, too.

### Fixed
- The profile showed the best Minesweeper time on the UNO card, and the home page an Elo rating for UNO, which has none.
- Persian layouts: names, numbers and sizes now line up with the text around them.
- Settings: title and description of tall rows stay together. The four card styles fit into the Spades dialog.
- Games without a time control showed two clocks at 0:00 until the first move.
- UNO: the first card of a round could land in the corner of the table, and Minesweeper tiles could stay a little out of place
  after the field had flown in.

### Performance
- While they wait for the player, the card tables repaint only the glow that moves: in a 2160x1350 window Spades went from
  about half a processor core to 3 % of one, UNO from 26 % to 8 %.

## 2.2.0 — UNO for up to eight players, and better playing cards

### Added
- **UNO** for 2-8 players with the official rules and the full 108-card deck: 0-9 in four colours, Skip, Reverse,
  Draw Two, Wild and Wild Draw Four (only legal without a card of the colour in play), drawing and keeping, the UNO call
  with catching (+2), reshuffling the discard pile, blocked rounds and scoring to 500 or 200 points or a single round.
  Optional stacking of +2/+4. Full how-to-play page and a description of every card.
- Computer players on four levels that only see their own cards: they save Wild cards, stay in their colours, punish a
  player about to go out, track which colours the next player lacks and avoid reversing into a near-winner.
- **Online UNO tables** on the Plota server: 2-8 seats, the host fills empty seats with computer players and starts the
  game, every player only receives their own hand, 30-second turns, rounds continue automatically, and a player who
  leaves is replaced by a computer player. Protocol version 3 (see `docs/PROTOCOL.md`).
- Animated UNO table: dealing, flying and flipping cards, a direction ring, colour chips, speech bubbles, a colour picker,
  a scoreboard, a table log and chat, round summaries, hints (**H**) and keys **D** draw, **K** keep, **U** UNO.
- **Card styles** for Spades: Classic, Royal, Midnight and Four colour (faces and backs), in Settings and the Spades setup.

### Fixed
- Spades cards showed one pip on every number card. Number cards now carry the correct number of pips in the classic
  layouts, Jack, Queen and King have illustrated faces and each ace has its own design.
- Persian layouts: score rows and log lines that start with a Latin name are now laid out right-to-left.

### Performance
- Card faces are rendered once per size and style and cached; opponents' fans are cached per card count. A full frame of
  an eight-player UNO table paints in about 4.5 ms (well inside the 16.7 ms of a 60 fps frame), and only the regions
  that change are repainted between animations.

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
