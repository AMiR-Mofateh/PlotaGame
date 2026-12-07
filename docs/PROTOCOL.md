# Plota network protocol (version 2)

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
| C → S | `{"t":"hello","v":2,"name":"Amir","rating":1350,"color":"#22d3ee"}` | Must be the first message. Wrong `v` → `error` + disconnect. |
| S → C | `{"t":"welcome","id":5,"name":"Amir","server":"Amir's server","v":2}` | `name` may be made unique (e.g. `Amir (2)`). |
| S → C | `{"t":"lobby","server":"…","rooms":[…],"players":[…]}` | Sent after every lobby change. |

Room entries: `{"id":1,"game":"chess","host":"Amir","players":1,"base":300000,"inc":2000,"state":"waiting|playing|finished"}`.
Player entries: `{"name":"Amir","rating":1350,"color":"#22d3ee","status":"lobby|waiting|playing"}`.

Game ids: `tictactoe`, `connect4`, `othello`, `gomoku`, `checkers`, `chess`, `dots`, `mancala`.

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
`resign`, `timeout`, `agreement`, `disconnect`.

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
{"plota":2,"name":"Amir's server","port":45454,"players":3,"open":1}
```

Clients listen on that port and list servers seen in the last five seconds.
