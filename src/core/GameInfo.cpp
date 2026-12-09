#include "GameInfo.h"

#include "IGame.h"
#include "games/Checkers.h"
#include "games/Chess.h"
#include "games/ConnectFour.h"
#include "games/DotsAndBoxes.h"
#include "games/Gomoku.h"
#include "games/Mancala.h"
#include "games/Othello.h"
#include "games/TicTacToe.h"

#include <QCoreApplication>

namespace plota {

namespace {

const std::array<GameInfo, kGameCount> kInfos = { {
    { GameKind::TicTacToe, "tictactoe", 2, 2 },
    { GameKind::ConnectFour, "connect4", 5, 2 },
    { GameKind::Othello, "othello", 10, 2 },
    { GameKind::Gomoku, "gomoku", 10, 2 },
    { GameKind::Checkers, "checkers", 15, 2 },
    { GameKind::Chess, "chess", 20, 2 },
    { GameKind::DotsAndBoxes, "dots", 8, 2 },
    { GameKind::Mancala, "mancala", 8, 2 },
    { GameKind::Minesweeper, "minesweeper", 5, 1 },
    { GameKind::Spades, "spades", 25, 4 },
    { GameKind::Uno, "uno", 15, 8 },
} };

QString tr(const char* text)
{
    return QCoreApplication::translate("plota::Games", text);
}

} // namespace

const GameInfo& gameInfo(GameKind kind)
{
    return kInfos[static_cast<int>(kind)];
}

const std::array<GameKind, kGameCount>& allGames()
{
    // Display order in the game library.
    static const std::array<GameKind, kGameCount> order = {
        GameKind::Uno, GameKind::Chess, GameKind::Spades, GameKind::Minesweeper, GameKind::ConnectFour, GameKind::Othello,
        GameKind::Checkers, GameKind::Gomoku, GameKind::DotsAndBoxes, GameKind::Mancala, GameKind::TicTacToe,
    };
    return order;
}

const std::array<GameKind, kBoardGameCount>& boardGames()
{
    static const std::array<GameKind, kBoardGameCount> order = {
        GameKind::Chess, GameKind::ConnectFour, GameKind::Othello, GameKind::Checkers,
        GameKind::Gomoku, GameKind::DotsAndBoxes, GameKind::Mancala, GameKind::TicTacToe,
    };
    return order;
}

bool isBoardGame(GameKind kind)
{
    return gameInfo(kind).isBoardGame();
}

bool isRatedGame(const QString& id)
{
    const auto kind = gameKindFromId(id);
    return !kind || gameInfo(*kind).isRated();
}

std::optional<GameKind> gameKindFromId(const QString& id)
{
    for (const GameInfo& info : kInfos)
        if (id == QLatin1String(info.id))
            return info.kind;
    return std::nullopt;
}

QString GameInfo::name() const
{
    switch (kind) {
    case GameKind::TicTacToe: return QCoreApplication::translate("plota::Games", "Tic-Tac-Toe");
    case GameKind::ConnectFour: return QCoreApplication::translate("plota::Games", "Connect Four");
    case GameKind::Othello: return QCoreApplication::translate("plota::Games", "Othello");
    case GameKind::Gomoku: return QCoreApplication::translate("plota::Games", "Gomoku");
    case GameKind::Checkers: return QCoreApplication::translate("plota::Games", "Checkers");
    case GameKind::Chess: return QCoreApplication::translate("plota::Games", "Chess");
    case GameKind::DotsAndBoxes: return QCoreApplication::translate("plota::Games", "Dots & Boxes");
    case GameKind::Mancala: return QCoreApplication::translate("plota::Games", "Mancala");
    case GameKind::Minesweeper: return QCoreApplication::translate("plota::Games", "Minesweeper");
    case GameKind::Spades: return QCoreApplication::translate("plota::Games", "Spades");
    case GameKind::Uno: return QCoreApplication::translate("plota::Games", "UNO");
    }
    return {};
}

QString GameInfo::tagline() const
{
    switch (kind) {
    case GameKind::TicTacToe: return QCoreApplication::translate("plota::Games", "Three in a row. Quick and classic.");
    case GameKind::ConnectFour: return QCoreApplication::translate("plota::Games", "Drop discs, connect four to win.");
    case GameKind::Othello: return QCoreApplication::translate("plota::Games", "Outflank and flip your rival's discs.");
    case GameKind::Gomoku: return QCoreApplication::translate("plota::Games", "Five stones in a row on a 15x15 board.");
    case GameKind::Checkers: return QCoreApplication::translate("plota::Games", "Jump, capture and crown your kings.");
    case GameKind::Chess: return QCoreApplication::translate("plota::Games", "The timeless game of kings.");
    case GameKind::DotsAndBoxes: return QCoreApplication::translate("plota::Games", "Close boxes, chain your captures.");
    case GameKind::Mancala: return QCoreApplication::translate("plota::Games", "Sow seeds, capture and fill your store.");
    case GameKind::Minesweeper: return QCoreApplication::translate("plota::Games", "Clear the minefield with pure logic.");
    case GameKind::Spades: return QCoreApplication::translate("plota::Games", "Bid, team up and take your tricks.");
    case GameKind::Uno: return QCoreApplication::translate("plota::Games", "Match colours, play action cards and shout UNO!");
    }
    return {};
}

QString GameInfo::rules() const
{
    switch (kind) {
    case GameKind::TicTacToe:
        return QCoreApplication::translate("plota::Games",
            "<p>Players take turns placing <b>X</b> and <b>O</b> on a 3&times;3 grid. X always starts.</p>"
            "<p>The first player to line up <b>three marks</b> in a row, column or diagonal wins. "
            "If the grid fills up without a line, the game is a draw.</p>");
    case GameKind::ConnectFour:
        return QCoreApplication::translate("plota::Games",
            "<p>Players take turns dropping a disc into one of the seven columns. The disc falls to the "
            "lowest free slot of that column.</p>"
            "<p>Connect <b>four of your discs</b> horizontally, vertically or diagonally to win. "
            "If the board fills up first, the game is a draw.</p>");
    case GameKind::Othello:
        return QCoreApplication::translate("plota::Games",
            "<p>Black moves first. Place a disc so that it <b>outflanks</b> one or more of your opponent's discs "
            "in a straight line (horizontal, vertical or diagonal). Every outflanked disc flips to your colour.</p>"
            "<p>If you have no legal move your turn is passed. When neither player can move, the player with "
            "<b>more discs</b> wins.</p>");
    case GameKind::Gomoku:
        return QCoreApplication::translate("plota::Games",
            "<p>Players take turns placing stones on the intersections of a 15&times;15 board. Black moves first.</p>"
            "<p>The first player to make an unbroken line of <b>five or more stones</b> horizontally, vertically or "
            "diagonally wins.</p>");
    case GameKind::Checkers:
        return QCoreApplication::translate("plota::Games",
            "<p>Pieces move one square diagonally forward onto empty dark squares. Jump over an adjacent enemy piece "
            "to capture it. <b>Captures are mandatory</b> and a multi-jump must be completed.</p>"
            "<p>A piece that reaches the far row is <b>crowned king</b> and may also move backwards. You lose when "
            "you have no pieces or no legal move. 40 moves without progress is a draw.</p>");
    case GameKind::Chess:
        return QCoreApplication::translate("plota::Games",
            "<p>The king moves one square in any direction, the queen any distance in a straight line, rooks "
            "horizontally or vertically, bishops diagonally and knights in an L-shape. Pawns move forward and "
            "capture diagonally.</p>"
            "<p>Special moves: <b>castling</b>, <b>en passant</b> and <b>promotion</b>. Checkmate the enemy king to "
            "win. Stalemate, threefold repetition, the fifty-move rule and insufficient material are draws.</p>");
    case GameKind::DotsAndBoxes:
        return QCoreApplication::translate("plota::Games",
            "<p>Take turns drawing a line between two neighbouring dots. Draw the <b>fourth side</b> of a box to "
            "claim it and move again.</p>"
            "<p>When every line is drawn, the player with <b>more boxes</b> wins. Tip: avoid drawing the third "
            "side of a box!</p>");
    case GameKind::Mancala:
        return QCoreApplication::translate("plota::Games",
            "<p>Pick one of your pits and sow its seeds one by one counter-clockwise, into your store but never "
            "into your opponent's. If the last seed lands in <b>your store</b>, you move again.</p>"
            "<p>If the last seed lands in an <b>empty pit on your side</b>, you capture it together with the seeds "
            "in the opposite pit. When one side runs out, the remaining seeds go to their owner. Most seeds wins.</p>");
    case GameKind::Minesweeper:
        return QCoreApplication::translate("plota::Games",
            "<p>The field hides a number of mines. <b>Left-click</b> a tile to reveal it; a number tells how many of "
            "its eight neighbours are mines. Your first click is always safe and opens an area.</p>"
            "<p><b>Right-click</b> (or long-press, or use flag mode) to plant a flag on a tile you know is a mine. "
            "Clicking a number whose mines are all flagged reveals its other neighbours at once (chording).</p>"
            "<p>Reveal every safe tile to win; uncovering a mine ends the game. With <b>No guessing</b> on, every "
            "board can be solved by logic alone.</p>");
    case GameKind::Spades:
        return QCoreApplication::translate("plota::Games",
            "<p>Four players in two partnerships: you (South) and your partner (North) against West and East. "
            "Each player gets 13 cards and, starting left of the dealer, <b>bids</b> how many tricks they expect "
            "to win. A bid of <b>Nil</b> promises to win no tricks at all.</p>"
            "<p>Follow the suit that was led if you can; otherwise play any card. <b>Spades are trumps</b>: the "
            "highest spade wins the trick, or else the highest card of the led suit. Spades cannot be led until "
            "one has been played (unless you hold nothing else).</p>"
            "<p><b>Scoring:</b> a team that wins at least its combined bid scores 10 points per bid trick plus 1 "
            "point per extra trick (a <b>bag</b>); falling short costs 10 points per bid trick. Nil scores +100 if "
            "made and -100 if not. Every 10 bags cost 100 points. The first team to reach the target score wins; "
            "a team that falls to -200 loses.</p>");
    case GameKind::Uno:
        return QCoreApplication::translate("plota::Games",
            "<p><b>Goal:</b> be the first to get rid of all your cards. Everyone starts with 7 cards; the top card of "
            "the deck starts the discard pile.</p>"
            "<p><b>Your turn:</b> play one card that matches the top card by <b>colour</b>, <b>number</b> or "
            "<b>symbol</b>, or play a Wild card. If you cannot (or do not want to) play, draw one card; if it can be "
            "played you may play it at once, otherwise your turn ends.</p>"
            "<p><b>The deck (108 cards):</b> in each colour (red, yellow, green, blue) one 0 and two each of 1-9, "
            "<b>Skip</b>, <b>Reverse</b> and <b>Draw Two</b>; plus four <b>Wild</b> and four <b>Wild Draw Four</b> "
            "cards.</p>"
            "<p><b>Skip:</b> the next player loses their turn. <b>Reverse:</b> play changes direction (with two "
            "players it works like a Skip). <b>Draw Two:</b> the next player draws two cards and loses their turn. "
            "<b>Wild:</b> play it on anything and choose the next colour. <b>Wild Draw Four:</b> choose the colour; "
            "the next player draws four and loses their turn. It may only be played when you hold no card of the "
            "current colour.</p>"
            "<p><b>UNO!</b> When you play your second-to-last card, press <b>UNO</b>. If you forget and another "
            "player catches you before the next player moves, you draw two cards.</p>"
            "<p><b>Scoring:</b> the player who goes out scores the cards left in everyone else's hand: number cards "
            "at face value, Skip, Reverse and Draw Two 20 points, Wild cards 50. The first player to reach the target "
            "score (500 by default) wins; you can also play a single round. Optional <b>stacking</b>: answer a Draw "
            "Two with a Draw Two (or a Wild Draw Four) and pass the growing penalty on.</p>");
    }
    return {};
}

QString GameInfo::sideName(int side) const
{
    switch (kind) {
    case GameKind::TicTacToe:
        return side == 0 ? QStringLiteral("X") : QStringLiteral("O");
    case GameKind::ConnectFour:
        return side == 0 ? QCoreApplication::translate("plota::Games", "Red")
                         : QCoreApplication::translate("plota::Games", "Yellow");
    case GameKind::Othello:
    case GameKind::Gomoku:
        return side == 0 ? QCoreApplication::translate("plota::Games", "Black")
                         : QCoreApplication::translate("plota::Games", "White");
    case GameKind::Checkers:
        return side == 0 ? QCoreApplication::translate("plota::Games", "Red")
                         : QCoreApplication::translate("plota::Games", "White");
    case GameKind::Chess:
        return side == 0 ? QCoreApplication::translate("plota::Games", "White")
                         : QCoreApplication::translate("plota::Games", "Black");
    case GameKind::DotsAndBoxes:
        return side == 0 ? QCoreApplication::translate("plota::Games", "Blue")
                         : QCoreApplication::translate("plota::Games", "Orange");
    case GameKind::Mancala:
        return side == 0 ? QCoreApplication::translate("plota::Games", "South")
                         : QCoreApplication::translate("plota::Games", "North");
    case GameKind::Minesweeper:
        return QCoreApplication::translate("plota::Games", "Player");
    case GameKind::Spades:
        return side == 0 ? QCoreApplication::translate("plota::Games", "North-South")
                         : QCoreApplication::translate("plota::Games", "East-West");
    case GameKind::Uno:
        return QCoreApplication::translate("plota::Games", "Player %1").arg(side + 1);
    }
    return {};
}

QString describeEndReason(const QString& reason)
{
    static const struct {
        const char* key;
        const char* text;
    } kReasons[] = {
        { "three_in_row", QT_TRANSLATE_NOOP("plota::Games", "Three in a row") },
        { "four_in_row", QT_TRANSLATE_NOOP("plota::Games", "Four in a row") },
        { "five_in_row", QT_TRANSLATE_NOOP("plota::Games", "Five in a row") },
        { "board_full", QT_TRANSLATE_NOOP("plota::Games", "The board is full") },
        { "most_discs", QT_TRANSLATE_NOOP("plota::Games", "More discs on the board") },
        { "equal_discs", QT_TRANSLATE_NOOP("plota::Games", "Equal number of discs") },
        { "no_pieces", QT_TRANSLATE_NOOP("plota::Games", "No pieces left") },
        { "no_moves", QT_TRANSLATE_NOOP("plota::Games", "No legal moves left") },
        { "no_progress", QT_TRANSLATE_NOOP("plota::Games", "40 moves without progress") },
        { "checkmate", QT_TRANSLATE_NOOP("plota::Games", "Checkmate") },
        { "stalemate", QT_TRANSLATE_NOOP("plota::Games", "Stalemate") },
        { "fifty_moves", QT_TRANSLATE_NOOP("plota::Games", "Fifty-move rule") },
        { "insufficient_material", QT_TRANSLATE_NOOP("plota::Games", "Insufficient material") },
        { "threefold_repetition", QT_TRANSLATE_NOOP("plota::Games", "Threefold repetition") },
        { "most_boxes", QT_TRANSLATE_NOOP("plota::Games", "More boxes claimed") },
        { "equal_boxes", QT_TRANSLATE_NOOP("plota::Games", "Equal number of boxes") },
        { "most_seeds", QT_TRANSLATE_NOOP("plota::Games", "More seeds in the store") },
        { "equal_seeds", QT_TRANSLATE_NOOP("plota::Games", "Equal number of seeds") },
        { "resign", QT_TRANSLATE_NOOP("plota::Games", "Resignation") },
        { "timeout", QT_TRANSLATE_NOOP("plota::Games", "Time ran out") },
        { "agreement", QT_TRANSLATE_NOOP("plota::Games", "Draw by agreement") },
        { "disconnect", QT_TRANSLATE_NOOP("plota::Games", "Opponent left the game") },
        { "cleared", QT_TRANSLATE_NOOP("plota::Games", "Minefield cleared") },
        { "mine", QT_TRANSLATE_NOOP("plota::Games", "Stepped on a mine") },
        { "abandoned", QT_TRANSLATE_NOOP("plota::Games", "Game abandoned") },
        { "target", QT_TRANSLATE_NOOP("plota::Games", "Target score reached") },
        { "mercy", QT_TRANSLATE_NOOP("plota::Games", "A team fell to -200") },
        { "out", QT_TRANSLATE_NOOP("plota::Games", "Played the last card") },
        { "left", QT_TRANSLATE_NOOP("plota::Games", "Left the table") },
    };
    for (const auto& r : kReasons)
        if (reason == QLatin1String(r.key))
            return tr(r.text);
    return reason;
}

QString aiLevelName(int level)
{
    switch (level) {
    case 0: return QCoreApplication::translate("plota::Games", "Easy");
    case 1: return QCoreApplication::translate("plota::Games", "Medium");
    case 2: return QCoreApplication::translate("plota::Games", "Hard");
    default: return QCoreApplication::translate("plota::Games", "Expert");
    }
}

int aiRating(int level)
{
    static constexpr int kRatings[kAiLevels] = { 800, 1200, 1600, 2000 };
    return kRatings[std::clamp(level, 0, kAiLevels - 1)];
}

std::unique_ptr<IGame> createGame(GameKind kind)
{
    switch (kind) {
    case GameKind::TicTacToe: return std::make_unique<GameAdapter<TicTacToe>>();
    case GameKind::ConnectFour: return std::make_unique<GameAdapter<ConnectFour>>();
    case GameKind::Othello: return std::make_unique<GameAdapter<Othello>>();
    case GameKind::Gomoku: return std::make_unique<GameAdapter<Gomoku>>();
    case GameKind::Checkers: return std::make_unique<GameAdapter<Checkers>>();
    case GameKind::Chess: return std::make_unique<ChessGame>();
    case GameKind::DotsAndBoxes: return std::make_unique<GameAdapter<DotsAndBoxes>>();
    case GameKind::Mancala: return std::make_unique<GameAdapter<Mancala>>();
    case GameKind::Minesweeper:
    case GameKind::Spades:
    case GameKind::Uno:
        break; // not two-player board games: they have their own engines and pages
    }
    return nullptr;
}

} // namespace plota
