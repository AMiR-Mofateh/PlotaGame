# Plota network protocol (version 3)

Plota uses a small, text-based protocol over **TCP** (default port **45454**).
Every message is one UTF-8 JSON object terminated by `\n`. Every object has a `"t"` (type) field.
Lines longer than 64 KiB close the connection.

The **server is authoritative**: it owns the rules engine of every room, validates each move,
keeps the clocks and decides the result. Clients only send *intentions*.

Moves are encoded as `"from:to:flag"` integers (see `plota::Move`), e.g. `"-1:3:0"` (Connect Four,
column 3) or `"12:28:0"` (chess, e2 → e4). The server decodes them against its legal move list.

## Handshake

| Direction | Message | Notes |
|---|---|---|
| C → S | `{"t":"hello","v":3,"name":"Amir","rating":1350,"color":"#22d3ee"}` | Must be the first message. Wrong `v` → `error` + disconnect. |
| S → C | `{"t":"welcome","id":5,"name":"Amir","server":"Amir's server","v":3}` | `name` may be made unique (e.g. `Amir (2)`). |
| S → C | `{"t":"lobby","server":"…","rooms":[…],"players":[…]}` | Sent after every lobby change. |

Room entries: `{"id":1,"game":"chess","host":"Amir","players":1,"max":2,"base":300000,"inc":2000,"state":"waiting|playing|finished"}`
(`max` is the number of seats: 2 for board games, 2-8 for UNO tables).
Player entries: `{"name":"Amir","rating":1350,"color":"#22d3ee","status":"lobby|waiting|playing"}`.

Game ids: `tictactoe`, `connect4`, `othello`, `gomoku`, `checkers`, `chess`, `dots`, `mancala`, `ultimate`, `uno`.
`ultimate` (Ultimate Tic-Tac-Toe) was added in 2.3; clients that do not know a game simply do not list its rooms, so
2.2 and 2.3 can share a server.

## Rooms and games

| Direction | Message | Notes |
|---|---|---|
| C → S | `{"t":"create","game":"chess","base":300000,"inc":2000,"side":-1}` | `side`: 0 = move first, 1 = second, -1 = random. Times in ms (0 = no clock). |
| S → C | `{"t":"room","room":1,"game":"chess","seat":0,"base":300000,"inc":2000}` | Waiting for an opponent. |
| C → S | `{"t":"join","room":1}` | |
| S → C | `{"t":"start","room":1,"game":"chess","seat":1,"players":[{…},{…}],"base":…,"inc":…,"clock":[ms0,ms1]}` | Sent to both players. |
| C → S | `{"t":"move","m":"12:28:0","ply":0}` | `ply` = number of moves already played (guards against duplicates). |
| S → C | `{"t":"moved","m":"12:28:0","ply":0,"clock":[ms0,ms1]}` | Broadcast to both players, including the mover. |
| S → C | `{"t":"over","result":"win","winner":0,"reason":"checkmate","clock":[…]}` | `result`: `win` / `draw`. |
| C → S | `{"t":"resign"}` | |
| C → S | `{"t":"draw","op":"offer"}` / `{"t":"draw","op":"accept"}` / `{"t":"draw","op":"decline"}` | |
| S → C | `{"t":"draw","op":"offer","from":"Bob"}` / `{"t":"draw","op":"declined"}` | |
| C → S | `{"t":"rematch"}` | When both players ask, a new game starts with colours swapped. |
| S → C | `{"t":"rematch","from":"Bob"}` | The opponent wants a rematch. |
| C → S | `{"t":"leave"}` | Leaving a running game counts as resignation. |
| S → C | `{"t":"opponent_left"}` | The room is closed; the client returns to the lobby. |

End reasons: `checkmate`, `stalemate`, `threefold_repetition`, `fifty_moves`, `insufficient_material`,
`four_in_row`, `three_in_row`, `five_in_row`, `board_full`, `most_discs`, `equal_discs`, `no_moves`,
`no_pieces`, `no_progress`, `most_boxes`, `equal_boxes`, `most_seeds`, `equal_seeds`,
`three_boards`, `most_boards`, `equal_boards` (Ultimate Tic-Tac-Toe),
`resign`, `timeout`, `agreement`, `disconnect`, `out` (UNO: a player went out), `left` (UNO).

## UNO tables (version 3)

UNO rooms are tables for 2-8 seats. The creator is the **host**: they fill empty seats with computer players and decide
when the game starts. The server runs the game (`plota::uno::Game` driven by `UnoDirector`), plays for the computer
seats and enforces a 30 s turn limit (on timeout it draws or keeps for the player). **Hands are hidden:** each player
only receives their own cards and the other players' card counts; the cards someone draws are only sent to that player.

| Direction | Message | Notes |
|---|---|---|
| C → S | `{"t":"create","game":"uno","seats":4,"target":500,"stack":false}` | `seats` 2-8, `target` 0 (one round), 200 or 500, `stack` = stacking +2/+4. |
| C → S | `{"t":"join","room":1}` | Takes a free seat while the table is waiting. |
| S → C | `{"t":"table","room":1,"game":"uno","max":4,"rules":{"target":500,"stack":false},"host":0,"me":2,"state":"waiting","seats":[{"name":"Amir","color":"#22d3ee","bot":false,"level":1},…]}` | Sent to everyone at the table after every change. |
| C → S | `{"t":"bot","op":"add","level":2}` / `{"t":"bot","op":"remove"}` | Host only, while waiting. `level` 0-4 (Easy … Master). |
| C → S | `{"t":"begin"}` | Host only, with at least two seats taken. |
| S → C | `{"t":"start","room":1,"game":"uno","seat":2,"players":[…],"rules":{…}}` | |
| S → C | `{"t":"uno","view":{…},"ev":[…],"left":24000,"thinking":-1}` | Your view of the table plus the events since the last message. `left` = ms left on your turn (-1 if it is not your turn), `thinking` = computer seat that is about to move. |
| C → S | `{"t":"uno","op":"play","i":3,"col":1,"call":false}` | Play card `i` of your hand; `col` = chosen colour for wild cards; `call` = say UNO with this card. |
| C → S | `{"t":"uno","op":"draw"}` / `{"t":"uno","op":"pass"}` | Draw a card (or take the pending penalty) / keep the card you drew. |
| C → S | `{"t":"uno","op":"uno"}` / `{"t":"uno","op":"catch","tg":1}` | Call UNO / catch seat `tg` that forgot to call it (+2 cards). |
| C → S | `{"t":"leave"}` | Leaving a running game hands your seat to a computer player named `<name> (bot)`. |

After a game the table returns to `"state":"waiting"` so the host can start another one. Cards are encoded as
`colour × 16 + value` (colours 0-3 red, yellow, green, blue, 4 = wild; values 0-9, 10 Skip, 11 Reverse, 12 Draw Two,
13 Wild, 14 Wild Draw Four). The `view` object carries `seat`, `n` (players), `phase` (0 turn, 1 drawn, 2 round over,
3 game over), `cur`, `dir`, `top`, `color`, `pending`, `pile`, `hand`, `counts`, `scores`, `uno` and the round results;
see `uno::viewToJson` / `uno::eventToJson` in `src/core/games/Uno.cpp`.

## Chat & misc

| Direction | Message |
|---|---|
| C → S | `{"t":"chat","text":"good luck!"}` (≤ 300 characters; room chat inside a room, lobby chat otherwise) |
| S → C | `{"t":"chat","from":"Amir","text":"good luck!","scope":"room|lobby"}` |
| C → S | `{"t":"ping","ts":123}` → S → C `{"t":"pong","ts":123}` |
| S → C | `{"t":"error","msg":"It is not your turn"}` |

## LAN discovery

Servers broadcast a UDP datagram to port **45455** every 1.5 s:

```json
{"plota":3,"name":"Amir's server","port":45454,"players":3,"open":1}
```

Clients listen on that port and list servers seen in the last five seconds.
