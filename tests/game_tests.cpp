// AI-assisted: T14; see markdown/T14/AI_Usage.md.
// Plain runner, like tests/t08_tests.cpp: checks remain active with NDEBUG.
// Run all scenarios, or one independently: game_tests [1..30].
#include "AI.h"
#include "Evaluator.h"
#include "Game.h"
#include "SaveManager.h"
#include "Settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
int checks = 0;
int failures = 0;
std::string context;

bool check(bool condition, const char* expression, int line)
{
    ++checks;
    if (!condition) {
        ++failures;
        std::cout << "  FAIL line " << line << " [" << context << "]: " << expression << '\n';
    }
    return condition;
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)
#define REQUIRE(...) do { if (!CHECK(__VA_ARGS__)) throw std::runtime_error("fixture/precondition failed"); } while (false)

bool saveToFile(const std::string& path, const Game& game)
{
    std::string error;
    return SaveManager::saveToFile(game, path, error);
}

bool loadFromFile(const std::string& path, Game& target)
{
    auto res = SaveManager::loadFromFile(path);
    if (!res.game) {
        return false;
    }
    target = std::move(*res.game);
    return true;
}

GameConfig config(int size = 9)
{
    GameConfig result;
    result.boardSize = size;
    return result;
}

Move move(const std::string& text, int size = 9)
{
    const auto parsed = parseMoveText(text, size);
    REQUIRE(parsed.has_value());
    return *parsed;
}

void play(Game& game, const std::string& text)
{
    const auto report = game.play(move(text, game.board().size()));
    REQUIRE(report.ok());
}

Game replay(const std::string& text, GameConfig cfg = config())
{
    Game game(cfg);
    std::istringstream tokens(text);
    std::string token;
    while (tokens >> token) play(game, token);
    return game;
}

bool samePosition(const Position& a, const Position& b)
{
    return a.board() == b.board() && a.board().hash() == b.board().hash()
        && a.toMove() == b.toMove() && a.lastMove() == b.lastMove()
        && a.consecutivePasses() == b.consecutivePasses()
        && a.capturesBy(Stone::Black) == b.capturesBy(Stone::Black)
        && a.capturesBy(Stone::White) == b.capturesBy(Stone::White)
        && a.positionHistory() == b.positionHistory();
}

bool sameConfig(const GameConfig& a, const GameConfig& b)
{
    return a.boardSize == b.boardSize && a.mode == b.mode && a.difficulty == b.difficulty
        && a.humanColor == b.humanColor && a.komi == b.komi;
}

bool sameScore(const ScoreBreakdown& a, const ScoreBreakdown& b)
{
    return a.blackStones == b.blackStones && a.whiteStones == b.whiteStones
        && a.blackTerritory == b.blackTerritory && a.whiteTerritory == b.whiteTerritory
        && a.neutralPoints == b.neutralPoints && a.deadBlackStones == b.deadBlackStones
        && a.deadWhiteStones == b.deadWhiteStones && a.komi == b.komi
        && a.blackTotal == b.blackTotal && a.whiteTotal == b.whiteTotal
        && a.winner == b.winner && a.areaOwner == b.areaOwner && a.margin() == b.margin();
}

bool sameGame(const Game& a, const Game& b)
{
    return sameConfig(a.config(), b.config()) && samePosition(a.position(), b.position())
        && a.phase() == b.phase() && a.moves() == b.moves() && a.deadStones() == b.deadStones()
        && a.canUndo() == b.canUndo() && a.canRedo() == b.canRedo()
        && a.redoMoves() == b.redoMoves() && sameScore(a.score(), b.score());
}

bool noDead(const Game& game)
{
    return std::none_of(game.deadStones().begin(), game.deadStones().end(), [](bool d) { return d; });
}

bool samePoints(std::vector<Point> a, std::vector<Point> b)
{
    const auto less = [](Point x, Point y) { return x.row < y.row || (x.row == y.row && x.col < y.col); };
    std::sort(a.begin(), a.end(), less);
    std::sort(b.begin(), b.end(), less);
    return a == b;
}

// Independent reconstruction catches stale incremental hashes and illegal survivors.
void invariants(const Position& pos)
{
    const auto& board = pos.board();
    Board reconstructed(board.size());
    bool live = true;
    for (int r = 0; r < board.size(); ++r) {
        for (int c = 0; c < board.size(); ++c) {
            const Point p{r, c};
            reconstructed.set(p, board.at(p));
            if (board.at(p) != Stone::Empty) live &= board.libertyCount(p) > 0;
        }
    }
    CHECK(live);
    CHECK(reconstructed.hash() == board.hash());
    CHECK(!pos.positionHistory().empty() && pos.positionHistory().back() == board.hash());
    CHECK(pos.toMove() == Stone::Black || pos.toMove() == Stone::White);
    CHECK(pos.capturesBy(Stone::Black) >= 0 && pos.capturesBy(Stone::White) >= 0);
}

void reject(Game& game, const Move& m, MoveError error)
{
    const Game before = game;
    if (game.phase() == Phase::Playing) {
        CHECK(game.position().checkMove(m) == error);
        CHECK(!game.position().isLegal(m));
        CHECK(sameGame(game, before));
    }
    const auto report = game.play(m);
    CHECK(!report.ok() && report.error == error);
    CHECK(report.player == before.toMove() && report.move == m);
    CHECK(report.captured.empty() && !report.enteredScoring);
    CHECK(sameGame(game, before));
}

void verifyCapture(const Game& before, const Game& after, const MoveReport& report,
                   const std::vector<Point>& captured)
{
    CHECK(report.ok() && report.player == before.toMove() && !report.enteredScoring);
    CHECK(samePoints(report.captured, captured));
    Board expected = before.board();
    expected.set(report.move.point, before.toMove());
    for (Point p : captured) expected.set(p, Stone::Empty);
    CHECK(after.board() == expected && after.board().hash() == expected.hash());
    CHECK(after.position().capturesBy(before.toMove())
          == before.position().capturesBy(before.toMove()) + static_cast<int>(captured.size()));
    CHECK(after.position().capturesBy(opponent(before.toMove()))
          == before.position().capturesBy(opponent(before.toMove())));
    CHECK(after.toMove() == opponent(before.toMove()) && after.position().consecutivePasses() == 0);
    auto history = before.position().positionHistory(); history.push_back(expected.hash());
    CHECK(after.position().positionHistory() == history);
    auto moves = before.moves(); moves.push_back(report.move);
    CHECK(after.moves() == moves && after.position().lastMove() == report.move);
    CHECK(after.deadStones() == before.deadStones());
}

std::string diagram(const Board& board)
{
    std::string result;
    for (int r = 0; r < board.size(); ++r) {
        for (int c = 0; c < board.size(); ++c) {
            const Stone s = board.at({r, c});
            result += s == Stone::Black ? 'X' : s == Stone::White ? 'O' : '.';
        }
        result += '\n';
    }
    return result;
}

// Atomically reserve a unique directory. Never remove a pre-existing directory.
// Each file-using scenario owns its own fixture, including when run in parallel.
struct Sandbox {
    fs::path root;
    Sandbox()
    {
        const auto stamp = Clock::now().time_since_epoch().count();
        for (int i = 0; i < 1000; ++i) {
            const auto candidate = fs::temp_directory_path()
                / ("gogame-t14-" + std::to_string(stamp) + "-" + std::to_string(i));
            if (fs::create_directory(candidate)) { root = candidate; return; }
        }
        throw std::runtime_error("cannot reserve test directory");
    }
    ~Sandbox()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
        CHECK(!ec);
    }
    Sandbox(const Sandbox&) = delete;
    Sandbox& operator=(const Sandbox&) = delete;
    fs::path file(const std::string& name = "game.gosave") const { return root / name; }
};

std::string read(const fs::path& path)
{
    std::ifstream in(path);
    REQUIRE(in.good());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void write(const fs::path& path, const std::string& text)
{
    std::ofstream out(path);
    REQUIRE(out.good());
    out << text;
    out.close();
    REQUIRE(!out.fail());
}

std::string replace(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
    return text;
}

Game ko()
{
    // Before W C8: Black B8 C9 C7 D8; White D9 D7 E8.
    // C8 captures D8, and Black D8 would exactly repeat the earlier board.
    return replay("B8 D9 C9 D7 C7 E8 D8 C8");
}

Game captureFixture()
{
    // White E5 in atari; Black to move at the unique capturing point F5.
    return replay("pass E5 E6 pass D5 pass E4 pass");
}

Game scoringFixture()
{
    return replay("A9 J1 B9 H1 pass pass");
}

void coordinates()
{
    for (int size : {9, 13, 19}) {
        for (int r = 0; r < size; ++r) for (int c = 0; c < size; ++c) {
            const Point p{r, c};
            const auto text = toGoCoordinate(p, size);
            CHECK(text.find('I') == std::string::npos);
            CHECK(parseGoCoordinate(text, size) == p);
            CHECK(parseMoveText(moveToText(Move::place(p), size), size) == Move::place(p));
        }
        CHECK(toGoCoordinate({-1, 0}, size) == "??");
        CHECK(toGoCoordinate({size, 0}, size) == "??");
        CHECK(toGoCoordinate({0, -1}, size) == "??");
        CHECK(toGoCoordinate({0, size}, size) == "??");  // fixed in Types.cpp (F15)
    }
    CHECK(toGoCoordinate({18, 0}, 19) == "A1");
    CHECK(toGoCoordinate({0, 18}, 19) == "T19");
    CHECK(parseGoCoordinate("j9", 9) == Point{0, 8});
    CHECK(parseGoCoordinate("A01", 9) == Point{8, 0}); // accepted by the actual parser
    for (const auto* text : {"", "A", "I1", "i9", "Z1", "T1", "A0", "A10", "A-1", "1A", " A1", "A1 ", "A1x", "A001"})
        CHECK(!parseGoCoordinate(text, 9));
    CHECK(Move::pass().isPass());
    CHECK(!Move::place({0, 0}).isPass());
    CHECK(moveToText(Move::pass(), 9) == "pass");
    CHECK(parseMoveText("pass", 9) == Move::pass());
    CHECK(!parseMoveText("PASS", 9));
    CHECK(!parseMoveText(" pass", 9));
    CHECK(opponent(Stone::Black) == Stone::White && opponent(Stone::White) == Stone::Black);
    CHECK(opponent(Stone::Empty) == Stone::Empty);
}

void emptyIntersection()
{
    for (int size : {9, 13, 19}) {
        Game game(config(size));
        CHECK(game.board().isEmpty() && game.board().hash() == 0);
        CHECK(game.toMove() == Stone::Black && game.phase() == Phase::Playing);
        CHECK(!game.canUndo() && !game.canRedo() && game.moves().empty());
        CHECK(game.deadStones().size() == static_cast<std::size_t>(size * size) && noDead(game));
        for (Point p : {Point{0, 0}, Point{0, size / 2}, Point{size / 2, size / 2}, Point{size - 1, size - 1}}) {
            const Game before = game;
            const Move m = Move::place(p);
            CHECK(game.position().checkMove(m) == MoveError::None);
            CHECK(sameGame(game, before));
            const auto report = game.play(m);
            CHECK(report.ok() && report.player == before.toMove() && report.move == m);
            CHECK(report.captured.empty() && !report.enteredScoring);
            CHECK(game.board().at(p) == before.toMove() && game.toMove() == opponent(before.toMove()));
            CHECK(game.moves().size() == before.moves().size() + 1 && game.position().lastMove() == m);
            CHECK(game.position().positionHistory().size() == before.position().positionHistory().size() + 1);
            invariants(game.position());
        }
        for (Point p : {Point{-1, 0}, Point{0, -1}, Point{size, 0}, Point{0, size}})
            reject(game, Move::place(p), MoveError::OffBoard);
    }
    Board board(9);
    CHECK(board.place({4, 4}, Stone::Empty).status == PlaceStatus::Occupied);
    CHECK(board.isEmpty() && board.hash() == 0);
    CHECK(board.neighbors({0, 0}).count == 2 && board.neighbors({0, 4}).count == 3);
    CHECK(board.neighbors({4, 4}).count == 4);
    CHECK(Board(0).size() == 2 && Board(100).size() == 19);
    CHECK(isValidBoardSize(9) && isValidBoardSize(13) && isValidBoardSize(19) && !isValidBoardSize(2));
}

void occupiedIntersection()
{
    Game game = replay("A9 B9 C9");
    REQUIRE(game.undo()); // rejection must preserve a pending redo tail too
    reject(game, move("A9"), MoveError::Occupied);
    reject(game, move("B9"), MoveError::Occupied);
    REQUIRE(game.redo());
    CHECK(game.board().at({0, 2}) == Stone::Black);
    Board board = game.board();
    const Board before = board;
    for (Stone s : {Stone::Black, Stone::White, Stone::Empty}) {
        const auto result = board.place({0, 0}, s);
        CHECK(result.status == PlaceStatus::Occupied && result.captured.empty());
        CHECK(board == before && board.hash() == before.hash());
    }
}

void singleCapture()
{
    Game game = replay("B9 A9");
    const Game before = game;
    const auto result = game.play(move("A8"));
    verifyCapture(before, game, result, {{0, 0}});
    CHECK(result.ok() && result.player == Stone::Black);
    CHECK(samePoints(result.captured, {{0, 0}}));
    CHECK(game.board().at({0, 0}) == Stone::Empty && game.board().at({1, 0}) == Stone::Black);
    CHECK(game.position().capturesBy(Stone::Black) == 1 && game.position().capturesBy(Stone::White) == 0);
    play(game, "H1"); play(game, "J1");
    const Game beforeWhite = game;
    const auto white = game.play(move("J2"));
    verifyCapture(beforeWhite, game, white, {{8, 8}});
    CHECK(white.ok() && samePoints(white.captured, {{8, 8}}));
    CHECK(game.position().capturesBy(Stone::Black) == 1 && game.position().capturesBy(Stone::White) == 1);
    invariants(game.position());
    std::cout << "  corner capture before:\n" << diagram(before.board()) << "  after both captures:\n" << diagram(game.board());
    Game center = captureFixture();
    const Game beforeCenter = center;
    const auto capture = center.play(move("F5"));
    verifyCapture(beforeCenter, center, capture, {{4, 4}});
    CHECK(capture.ok() && samePoints(capture.captured, {{4, 4}}));
    CHECK(center.position().capturesBy(Stone::Black) == 1);
    invariants(center.position());
}

void multipleGroups()
{
    Game game = replay("A9 B9 C9 B7 B6 pass A7 pass C7 pass");
    CHECK(game.board().groupAt({0, 1}).stones.size() == 1);
    CHECK(game.board().groupAt({2, 1}).stones.size() == 1);
    CHECK(game.board().libertyCount({0, 1}) == 1 && game.board().libertyCount({2, 1}) == 1);
    const Game before = game;
    const auto result = game.play(move("B8"));
    verifyCapture(before, game, result, {{0, 1}, {2, 1}});
    CHECK(result.ok() && samePoints(result.captured, {{0, 1}, {2, 1}}));
    CHECK(game.position().capturesBy(Stone::Black) == 2);
    CHECK(game.board().stoneCount(Stone::White) == 0);
    CHECK(game.board().stoneCount(Stone::Black) == before.board().stoneCount(Stone::Black) + 1);
    invariants(game.position());
}

void connectedCapture()
{
    Game chain = replay("C8 C7 C6 D7 B7 pass D8 pass D6 pass");
    CHECK(samePoints(chain.board().groupAt({2, 2}).stones, {{2, 2}, {2, 3}}));
    CHECK(samePoints(chain.board().groupAt({2, 2}).liberties, {{2, 4}}));
    const Game beforeChain = chain;
    const auto result = chain.play(move("E7"));
    verifyCapture(beforeChain, chain, result, {{2, 2}, {2, 3}});
    CHECK(result.ok() && samePoints(result.captured, {{2, 2}, {2, 3}}));
    CHECK(chain.position().capturesBy(Stone::Black) == 2 && chain.board().stoneCount(Stone::White) == 0);
    invariants(chain.position());

    // The L-shaped group touches the capturing point twice; its stones
    // must appear only once each in the captured list.
    Game bent = replay("B9 B8 A8 C8 C9 B7 D8 pass B6 pass A7 pass");
    const Game beforeBent = bent;
    CHECK(bent.board().groupAt({1, 1}).stones.size() == 3);
    const auto captured = bent.play(move("C7"));
    verifyCapture(beforeBent, bent, captured, {{1, 1}, {1, 2}, {2, 1}});
    CHECK(bent.board().stoneCount(Stone::White) == 0 && bent.board().libertyCount({2, 2}) > 0);
    invariants(bent.position());
}

void suicide()
{
    Game corner = replay("pass B9 pass A8");
    reject(corner, move("A9"), MoveError::Suicide);
    Game center = replay("pass E6 pass E4 pass D5 pass F5");
    reject(center, move("E5"), MoveError::Suicide);
    Game edge = replay("pass D9 pass F9 pass E8");
    reject(edge, move("E9"), MoveError::Suicide);
    Game chain = replay("A9 A8 pass B8 pass C9");
    CHECK(chain.board().libertyCount({0, 0}) == 1);
    reject(chain, move("B9"), MoveError::Suicide);
    Board board = chain.board();
    const Board before = board;
    const auto result = board.place({0, 1}, Stone::Black);
    CHECK(result.status == PlaceStatus::Suicide && result.captured.empty());
    CHECK(board == before && board.hash() == before.hash());
    invariants(chain.position());
}

void captureNotSuicide()
{
    Game game = replay("B9 A9 pass A7 pass B8");
    for (Point p : game.board().neighbors({1, 0})) CHECK(game.board().at(p) == Stone::White);
    CHECK(game.position().isLegal(move("A8")));
    const Game before = game;
    const auto result = game.play(move("A8"));
    verifyCapture(before, game, result, {{0, 0}});
    CHECK(result.ok() && samePoints(result.captured, {{0, 0}}));
    CHECK(game.board().at({1, 0}) == Stone::Black && game.board().libertyCount({1, 0}) == 1);
    CHECK(game.position().capturesBy(Stone::Black) == 1);
    CHECK(game.board().at({2, 0}) == Stone::White && game.board().at({1, 1}) == Stone::White);
    invariants(game.position());
}

void koRejected()
{
    Game game = ko();
    CHECK(game.position().capturesBy(Stone::White) == 1);
    reject(game, move("D8"), MoveError::Superko);
    // Passes change turn, not board history. Resume must retain the entire
    // positional-superko history, so waiting alone cannot legalize recapture.
    play(game, "pass"); play(game, "pass");
    REQUIRE(game.resumePlay());
    reject(game, move("D8"), MoveError::Superko);
    play(game, "J1"); play(game, "H1");
    const auto recapture = game.play(move("D8"));
    CHECK(recapture.ok() && samePoints(recapture.captured, {{1, 2}}));
    CHECK(game.position().capturesBy(Stone::Black) == 1);
    invariants(game.position());
}

void passScoring()
{
    Game game = replay("A9 B9");
    const Position before = game.position();
    const auto first = game.play(Move::pass());
    CHECK(first.ok() && !first.enteredScoring && first.captured.empty() && first.player == Stone::Black);
    CHECK(game.phase() == Phase::Playing && game.position().consecutivePasses() == 1 && game.toMove() == Stone::White);
    CHECK(game.position().positionHistory() == before.positionHistory() && game.board() == before.board());
    const auto second = game.play(Move::pass());
    CHECK(second.ok() && second.enteredScoring && second.player == Stone::White);
    CHECK(game.phase() == Phase::Scoring && game.position().consecutivePasses() == 2 && noDead(game));
    CHECK(game.toMove() == Stone::Black && game.position().lastMove() == Move::pass());
    reject(game, Move::pass(), MoveError::GameNotInProgress);
    reject(game, move("C9"), MoveError::GameNotInProgress);

    // checkMove() explicitly declares a terminal Position illegal. Its
    // mutating API must obey that same rule, independently of Game's guard.
    const Position terminal = game.position();
    for (Move m : {Move::pass(), move("C9")}) {
        Position pos = terminal;
        CHECK(pos.checkMove(m) == MoveError::GameNotInProgress);
        const auto result = pos.play(m);
        CHECK(!result.ok() && result.error == MoveError::GameNotInProgress);
        CHECK(samePosition(pos, terminal));
    }
}

void resetsPasses()
{
    Game game = replay("A9 pass");
    CHECK(game.position().consecutivePasses() == 1);
    reject(game, move("A9"), MoveError::Occupied);
    reject(game, Move::place({-1, 0}), MoveError::OffBoard);
    play(game, "B9");
    CHECK(game.position().consecutivePasses() == 0 && game.phase() == Phase::Playing);
    play(game, "pass");
    CHECK(game.phase() == Phase::Playing && game.position().consecutivePasses() == 1);
    play(game, "C9");
    CHECK(game.position().consecutivePasses() == 0);
    play(game, "pass"); play(game, "pass");
    CHECK(game.phase() == Phase::Scoring);
}

void undoRedo()
{
    Game game(config());
    CHECK(!game.undo() && !game.redo() && game.undoTurn() == 0 && game.redoTurn() == 0);
    std::vector<Game> states{game};
    for (const auto* text : {"B9", "A9", "A8", "pass"}) {
        play(game, text);
        states.push_back(game);
    }
    for (int i = 3; i >= 0; --i) {
        REQUIRE(game.undo());
        CHECK(samePosition(game.position(), states[i].position()));
        CHECK(game.moves() == states[i].moves() && game.deadStones() == states[i].deadStones());
        invariants(game.position());
    }
    CHECK(!game.undo());
    CHECK(game.redoMoves() == states.back().moves());
    for (int i = 1; i <= 4; ++i) {
        REQUIRE(game.redo());
        CHECK(samePosition(game.position(), states[i].position()));
        CHECK(game.moves() == states[i].moves());
    }
    CHECK(!game.redo() && sameGame(game, states.back()));
    REQUIRE(game.undo());
    reject(game, move("B9"), MoveError::Occupied);
    play(game, "J1");
    CHECK(!game.canRedo() && game.redoMoves().empty());
    CHECK(game.undoTurn() == 1 && game.redoTurn() == 1);
}

void undoKo()
{
    Game game = ko();
    const Game captured = game;
    REQUIRE(game.undo());
    CHECK(game.position().capturesBy(Stone::White) == 0 && game.toMove() == Stone::White);
    CHECK(game.board().at({1, 3}) == Stone::Black && game.board().at({1, 2}) == Stone::Empty);
    CHECK(game.position().isLegal(move("C8")));
    REQUIRE(game.redo());
    CHECK(sameGame(game, captured));
    reject(game, move("D8"), MoveError::Superko);
    REQUIRE(game.undo());
    play(game, "C8"); // replay after undo must not see discarded future hashes
    CHECK(sameGame(game, captured));
    reject(game, move("D8"), MoveError::Superko);
}

void undoScoring()
{
    Game game = scoringFixture();
    REQUIRE(game.toggleDeadGroup({0, 0}));
    const Game marked = game;
    REQUIRE(game.undo());
    CHECK(game.phase() == Phase::Playing && game.position().consecutivePasses() == 1 && noDead(game));
    REQUIRE(game.redo());
    CHECK(sameGame(game, marked));
    REQUIRE(game.undo());
    play(game, "E5");
    CHECK(game.phase() == Phase::Playing && game.position().consecutivePasses() == 0);
    CHECK(!game.canRedo() && noDead(game));
}

void aiExchangeUndo()
{
    for (Stone human : {Stone::Black, Stone::White}) {
        auto cfg = config(); cfg.mode = GameMode::PlayerVsAI; cfg.humanColor = human;
        Game game(cfg);
        CHECK(game.aiColor() == opponent(human) && game.isAIGame());
        if (human == Stone::White) {
            CHECK(game.isAITurn());
            play(game, "E5");
            const Game before = game;
            CHECK(game.undoTurn() == 0 && sameGame(game, before)); // lone AI opening rolls back the undo
        }
        CHECK(!game.isAITurn() && game.toMove() == human);
        const Game before = game;
        play(game, "A9");
        CHECK(game.isAITurn());
        play(game, "B9");
        const Game exchange = game;
        CHECK(game.undoTurn() == 2);
        CHECK(samePosition(game.position(), before.position()) && game.moves() == before.moves());
        CHECK(game.redoTurn() == 2 && sameGame(game, exchange));
        play(game, "C9"); // human cancels their own unanswered move
        CHECK(game.undoTurn() == 1 && samePosition(game.position(), exchange.position()));
        CHECK(game.redoTurn() == 1 && game.isAITurn());
    }
}

void resumeAccept()
{
    Game game(config());
    const Game fresh = game;
    CHECK(!game.resumePlay() && !game.acceptScore() && sameGame(game, fresh));
    game = scoringFixture();
    REQUIRE(game.toggleDeadGroup({0, 0}));
    const auto board = game.board();
    const auto history = game.position().positionHistory();
    const auto moves = game.moves();
    const Stone turn = game.toMove();
    REQUIRE(game.resumePlay());
    CHECK(game.phase() == Phase::Playing && noDead(game) && game.position().consecutivePasses() == 0);
    CHECK(game.board() == board && game.toMove() == turn && game.moves() == moves);
    CHECK(game.position().positionHistory() == history && !game.canRedo());
    play(game, "E5"); play(game, "pass"); play(game, "pass");
    REQUIRE(game.toggleDeadGroup({0, 0}));
    const auto score = game.score();
    REQUIRE(game.acceptScore());
    CHECK(game.phase() == Phase::Finished && sameScore(game.score(), score));
    const Game finished = game;
    CHECK(!game.undo() && !game.redo() && !game.canUndo() && !game.canRedo());
    CHECK(game.undoTurn() == 0 && game.redoTurn() == 0);
    CHECK(!game.resumePlay() && !game.acceptScore() && !game.toggleDeadGroup({0, 0}));
    reject(game, Move::pass(), MoveError::GameNotInProgress);
    CHECK(sameGame(game, finished));
    game.reset();
    CHECK(game.phase() == Phase::Playing && game.board().isEmpty() && !game.canUndo() && noDead(game));
}

void areaScoring()
{
    for (int size : {2, 9, 13, 19}) {
        Board board(size);
        const auto empty = scoreByArea(board, {}, 7.5);
        CHECK(empty.blackTotal == 0 && empty.whiteTotal == 7.5 && empty.neutralPoints == board.area());
        CHECK(empty.winner == Stone::White && empty.margin() == 7.5);
        CHECK(empty.areaOwner == std::vector<Stone>(board.area(), Stone::Empty));
        CHECK(scoreByArea(board, {}, 0).winner == Stone::Empty);
        CHECK(scoreByArea(board, {}, -2).winner == Stone::Black);
        for (Stone color : {Stone::Black, Stone::White}) {
            board.set({0, 0}, color);
            const Board before = board;
            const auto one = scoreByArea(board, {}, 0);
            CHECK(one.winner == color && one.neutralPoints == 0 && one.margin() == board.area());
            CHECK(one.areaOwner == std::vector<Stone>(board.area(), color));
            CHECK(board == before && board.hash() == before.hash());
            board.set({0, 0}, Stone::Empty);
        }
    }
    Board split(9);
    for (int r = 0; r < 9; ++r) { split.set({r, 2}, Stone::Black); split.set({r, 6}, Stone::White); }
    const auto result = scoreByArea(split, {}, 7.5);
    CHECK(result.blackStones == 9 && result.whiteStones == 9);
    CHECK(result.blackTerritory == 18 && result.whiteTerritory == 18 && result.neutralPoints == 27);
    CHECK(result.blackTotal == 27 && result.whiteTotal == 34.5 && result.margin() == 7.5);
    for (int r = 0; r < 9; ++r) for (int c = 0; c < 9; ++c)
        CHECK(result.areaOwner[r * 9 + c] == (c <= 2 ? Stone::Black : c >= 6 ? Stone::White : Stone::Empty));
    CHECK(result.blackStones + result.whiteStones + result.blackTerritory + result.whiteTerritory + result.neutralPoints == 81);
    std::vector<bool> shortFlags(1, true);
    CHECK(sameScore(scoreByArea(split, shortFlags, 7.5), result)); // mark on empty ignored
    std::vector<bool> oversized(100, false); oversized[99] = true;
    CHECK(sameScore(scoreByArea(split, oversized, 7.5), result));
    Board full(2);
    full.set({0, 0}, Stone::Black); full.set({0, 1}, Stone::Black);
    full.set({1, 0}, Stone::White); full.set({1, 1}, Stone::White);
    const auto tie = scoreByArea(full, {}, 0);
    CHECK(tie.blackTotal == 2 && tie.whiteTotal == 2 && tie.winner == Stone::Empty && tie.margin() == 0);
}

void deadStones()
{
    Game game = replay("A9 J1 B9 H1 C8 G2"); // C8 diagonal to B9, separate group
    CHECK(!game.toggleDeadGroup({0, 0}) && noDead(game));
    play(game, "pass"); play(game, "pass");
    const Board before = game.board();
    const auto history = game.position().positionHistory();
    const auto baseline = game.score();
    REQUIRE(game.toggleDeadGroup({0, 1}));
    CHECK(game.isDead({0, 0}) && game.isDead({0, 1}) && !game.isDead({1, 2}));
    CHECK(!game.isDead({8, 8}) && !game.isDead({-1, 0}));
    const auto marked = game.score();
    CHECK(marked.deadBlackStones == 2 && marked.blackStones == baseline.blackStones - 2);
    CHECK(marked.deadWhiteStones == 0 && game.board() == before && game.board().hash() == before.hash());
    CHECK(game.position().positionHistory() == history && game.position().capturesBy(Stone::White) == 0);
    const Game snapshot = game;
    CHECK(!game.toggleDeadGroup({4, 4}) && !game.toggleDeadGroup({-1, 0}) && !game.toggleDeadGroup({9, 9}));
    CHECK(sameGame(game, snapshot));
    REQUIRE(game.toggleDeadGroup({0, 0}));
    CHECK(noDead(game) && sameScore(game.score(), baseline));
    REQUIRE(game.toggleDeadGroup({8, 8}));
    CHECK(game.isDead({8, 7}) && game.score().deadWhiteStones == 2);

    Board eye(9);
    eye.set({0, 1}, Stone::Black); eye.set({1, 0}, Stone::Black); eye.set({0, 0}, Stone::White);
    std::vector<bool> marks(81, false); marks[0] = true;
    const auto scored = scoreByArea(eye, marks, 0);
    CHECK(scored.deadWhiteStones == 1 && scored.whiteStones == 0 && scored.blackStones == 2);
    CHECK(scored.blackTerritory == 79 && scored.blackTotal == 81 && scored.areaOwner[0] == Stone::Black);
    CHECK(eye.at({0, 0}) == Stone::White); // virtual removal only
    std::cout << "  dead-stone board (O virtually removed):\n" << diagram(eye)
              << "  black area=" << scored.blackTotal << " dead White=" << scored.deadWhiteStones << '\n';
}

void saveRoundTrip()
{
    Sandbox box;
    for (int size : {9, 13, 19}) {
        auto cfg = config(size); cfg.mode = GameMode::PlayerVsAI;
        cfg.difficulty = Difficulty::Hard; cfg.humanColor = Stone::White; cfg.komi = 6.5;
        Game game(cfg);
        for (Point p : {Point{0, 1}, Point{0, 0}, Point{1, 0}}) REQUIRE(game.play(Move::place(p)).ok());
        REQUIRE(game.play(Move::pass()).ok());
        const Game before = game;
        REQUIRE(saveToFile(box.file().string(), game));
        CHECK(sameGame(game, before));
        Game loaded;
        REQUIRE(loadFromFile(box.file().string(), loaded));
        CHECK(sameGame(loaded, game));
        // Compare every reconstructed undo state, not just the final grid.
        Game original = game;
        while (original.canUndo()) {
            REQUIRE(original.undo()); REQUIRE(loaded.undo());
            CHECK(sameGame(loaded, original));
        }
        while (original.canRedo()) {
            REQUIRE(original.redo()); REQUIRE(loaded.redo());
            CHECK(sameGame(loaded, original));
        }
    }
    Game game = ko();
    REQUIRE(saveToFile(box.file().string(), game));
    Game loaded(config()); REQUIRE(loadFromFile(box.file().string(), loaded));
    CHECK(sameGame(loaded, game));
    reject(loaded, move("D8"), MoveError::Superko);
}

void saveScoring()
{
    Sandbox box;
    Game game = scoringFixture();
    for (bool marked : {false, true}) {
        if (marked) REQUIRE(game.toggleDeadGroup({0, 0}));
        const Game before = game;
        REQUIRE(saveToFile(box.file().string(), game));
        CHECK(sameGame(game, before));
        Game loaded(config()); REQUIRE(loadFromFile(box.file().string(), loaded));
        CHECK(sameGame(loaded, game));
        CHECK(loaded.phase() == Phase::Scoring && loaded.position().consecutivePasses() == 2);
        REQUIRE(loaded.undo()); CHECK(loaded.phase() == Phase::Playing && noDead(loaded));
        REQUIRE(loaded.redo()); CHECK(sameGame(loaded, game));
    }
    // Resume is a public legal transition, but is absent from the serialized
    // move list. Valid writer output should still restore the live game.
    REQUIRE(game.resumePlay());
    play(game, "E5");
    REQUIRE(saveToFile(box.file().string(), game));
    Game loaded(config());
    const bool restored = loadFromFile(box.file().string(), loaded);
    CHECK(restored);
    CHECK(sameGame(loaded, game));
}

void malformedSaves()
{
    Sandbox box;
    const Game valid = replay("A9 B9");
    REQUIRE(saveToFile(box.file().string(), valid));
    const auto original = read(box.file());
    std::vector<std::pair<std::string, std::string>> variants;
    const auto mutation = [&](const std::string& label, const std::string& from, const std::string& to) {
        variants.emplace_back(label, replace(original, from, to));
    };
    mutation("magic", "GOGAME_SAVE 1", "GOGAME_SAVE 2");
    mutation("invalid size", "size 9", "size 7");
    mutation("size overflow", "size 9", "size 9999999999999999999999999999");
    mutation("komi suffix", "komi 7.5", "komi 7.5x");
    mutation("komi word", "komi 7.5", "komi abc");
    mutation("mode", "mode pvp", "mode team");
    mutation("difficulty", "difficulty medium", "difficulty expert");
    mutation("human", "human black", "human empty");
    mutation("phase", "phase playing", "phase unknown");
    mutation("turn mismatch", "to_move black", "to_move white");
    mutation("pass mismatch", "passes 0", "passes 1");
    mutation("negative passes", "passes 0", "passes -1");
    mutation("capture mismatch", "captures 0 0", "captures 1 0");
    mutation("negative captures", "captures 0 0", "captures 0 -1");
    mutation("move count", "moves 2 A9 B9", "moves 1 A9 B9");
    mutation("negative count", "moves 2 A9 B9", "moves -1");
    mutation("illegal occupied replay", "moves 2 A9 B9", "moves 2 A9 A9");
    mutation("invalid coordinate", "moves 2 A9 B9", "moves 2 A9 I9");
    mutation("off-board coordinate", "moves 2 A9 B9", "moves 2 A9 T19");
    mutation("illegal redo", "redo 0", "redo 1 A9");
    mutation("redo count", "redo 0", "redo 1");
    mutation("dead outside scoring", "dead 0", "dead 1 A9");
    mutation("negative dead index", "dead 0", "dead 1 -1");
    mutation("large dead index", "dead 0", "dead 1 81");
    mutation("missing keyword", "board\n", "");
    mutation("extra header token", "size 9", "size 9 extra");
    mutation("board mismatch", "XO.......", "X........");
    mutation("board alphabet", "XO.......", "XZ.......");
    mutation("short board row", "XO.......", "XO......");
    mutation("long board row", "XO.......", "XO........");
    mutation("missing end", "end\n", "");
    variants.emplace_back("empty file", "");
    variants.emplace_back("truncated header", original.substr(0, 30));
    variants.emplace_back("trailing garbage", original + "junk\n");
    // Full-token numeric parsing is required by the strict on-disk format.
    mutation("numeric suffix size", "size 9", "size 9x");
    mutation("numeric suffix passes", "passes 0", "passes 0x");
    mutation("numeric suffix captures", "captures 0 0", "captures 0x 0");
    mutation("numeric suffix moves", "moves 2 A9 B9", "moves 2x A9 B9");
    mutation("numeric suffix redo", "redo 0", "redo 0x");
    mutation("numeric suffix dead", "dead 0", "dead 0x");
    mutation("multiple decimal points", "komi 7.5", "komi 7..5");
    for (const auto& [label, text] : variants) {
        context = "21: " + label;
        write(box.file("bad.gosave"), text);
        Game target = replay("E5 F5 G5"); REQUIRE(target.undo());
        const Game before = target;
        CHECK(!loadFromFile(box.file("bad.gosave").string(), target));
        CHECK(sameGame(target, before));
    }
    // A partial connected dead group and dead marks on empty cells cannot
    // be faithfully restored, even with an otherwise valid scoring save.
    Game scoring = scoringFixture(); REQUIRE(scoring.toggleDeadGroup({0, 0}));
    REQUIRE(saveToFile(box.file().string(), scoring));
    const auto text = read(box.file());
    for (const auto* dead : {"dead 1 A9", "dead 1 E5"}) {
        context = "21: invalid scoring dead set";
        write(box.file("bad.gosave"), replace(text, "dead 2 A9 B9", dead));
        Game target = valid; const Game before = target;
        CHECK(!loadFromFile(box.file("bad.gosave").string(), target));
        CHECK(sameGame(target, before));
    }
    // Actual illegal ko replay must fail even when token syntax is valid.
    Game k = ko(); REQUIRE(saveToFile(box.file().string(), k));
    write(box.file("bad.gosave"), replace(read(box.file()),
        "moves 8 B8 D9 C9 D7 C7 E8 D8 C8", "moves 9 B8 D9 C9 D7 C7 E8 D8 C8 D8"));
    Game target = valid; const Game before = target;
    CHECK(!loadFromFile(box.file("bad.gosave").string(), target));
    CHECK(sameGame(target, before));
}

void saveFiles()
{
    Sandbox box;
    Game game = replay("B9 A9 A8"); const Game before = game;
    CHECK(saveToFile(box.file("missing/slot.gosave").string(), game));
    CHECK(!saveToFile(box.root.string(), game));
    CHECK(sameGame(game, before));
    Game target = replay("E5 F5 G5"); REQUIRE(target.undo()); const Game targetBefore = target;
    CHECK(!loadFromFile(box.file("absent.gosave").string(), target));
    CHECK(!loadFromFile(box.root.string(), target));
    CHECK(sameGame(target, targetBefore));
    const auto path = box.file("slot with spaces.gosave");
    write(path, std::string(5000, 'z'));
    REQUIRE(saveToFile(path.string(), game));
    const auto data = read(path);
    CHECK(data.starts_with("GOGAME_SAVE 1\nsize 9\nkomi 7.5\n"));
    CHECK(data.find("captures 1 0\nmoves 3 B9 A9 A8\nredo 0\ndead 0\nboard\n") != std::string::npos);
    CHECK(data.ends_with("end\n") && data.find("zz") == std::string::npos); // no old trailing data
    REQUIRE(loadFromFile(path.string(), target)); CHECK(sameGame(target, game));
    REQUIRE(game.undo());
    REQUIRE(saveToFile(path.string(), game));
    CHECK(read(path).find("redo 1 A8\n") != std::string::npos);
    REQUIRE(loadFromFile(path.string(), target));
    CHECK(target.moves() == game.moves() && target.board() == game.board() &&
          target.canRedo() && target.redoMoves() == game.redoMoves());
    const Game unchanged = target;
    // F04: a finished game reloads as finished (replay + recorded Accept).
    Game finished = scoringFixture(); REQUIRE(finished.acceptScore());
    REQUIRE(saveToFile(path.string(), finished));
    Game finishedLoaded;
    REQUIRE(loadFromFile(path.string(), finishedLoaded));
    CHECK(finishedLoaded.phase() == Phase::Finished && finishedLoaded.board() == finished.board());
    REQUIRE(fs::remove(path));
    CHECK(!loadFromFile(path.string(), target) && sameGame(target, unchanged));
}

bool sameSettings(const Settings& a, const Settings& b)
{
    return a.boardTheme == b.boardTheme && a.stoneStyle == b.stoneStyle && a.soundEnabled == b.soundEnabled
        && a.soundTheme == b.soundTheme && std::abs(a.soundVolume - b.soundVolume) < 1e-6f
        && a.musicEnabled == b.musicEnabled && a.musicTrack == b.musicTrack
        && std::abs(a.musicVolume - b.musicVolume) < 1e-6f && a.showCoordinates == b.showCoordinates;
}

void settingsPersistence()
{
    Sandbox box; const auto path = box.file("settings.cfg");
    CHECK(sameSettings(loadSettings(path), Settings{}));
    write(path, ""); CHECK(sameSettings(loadSettings(path), Settings{}));
    Settings settings;
    settings.boardTheme = 4; settings.stoneStyle = 2; settings.soundEnabled = false;
    settings.soundTheme = 2; settings.soundVolume = 0.125f; settings.musicEnabled = false;
    settings.musicTrack = 2; settings.musicVolume = 0.875f; settings.showCoordinates = false;
    REQUIRE(saveSettings(settings, path));
    CHECK(sameSettings(loadSettings(path), settings));
    REQUIRE(saveSettings(Settings{}, path)); CHECK(sameSettings(loadSettings(path), Settings{}));
    write(path, "board_theme=999\nstone_style=-4\nsound_theme=999\nmusic_track=-5\nsound_volume=-2\nmusic_volume=2\n");
    const auto clamped = loadSettings(path);
    CHECK(clamped.boardTheme == static_cast<int>(boardThemeNames().size()) - 1 && clamped.stoneStyle == 0);
    CHECK(clamped.soundTheme == static_cast<int>(soundThemeNames().size()) - 1 && clamped.musicTrack == 0);
    CHECK(clamped.soundVolume == 0 && clamped.musicVolume == 1);
    write(path, "no delimiter\nboard_theme=abc\nstone_style=\nsound_volume=oops\nunknown=5\nshow_coordinates=0\n");
    Settings partial; partial.showCoordinates = false;
    CHECK(sameSettings(loadSettings(path), partial));
    write(path, "board_theme=1\nboard_theme=3\nsound_volume=0\nmusic_volume=1\n");
    const auto last = loadSettings(path);
    CHECK(last.boardTheme == 3 && last.soundVolume == 0 && last.musicVolume == 1);
    CHECK(!saveSettings(settings, box.file("missing/settings.cfg")));
    CHECK(!saveSettings(settings, box.root));
}

void evaluatorBasics()
{
    for (int size : {9, 13, 19}) {
        Position empty(size);
        CHECK(go::evaluatePosition(empty, Stone::Black) == 0);
        CHECK(go::evaluatePosition(empty, Stone::White) == 0);
    }
    for (const auto& [size, p, expected] : std::vector<std::tuple<int, Point, float>>{
             // material 1 + 0.5 * sum(count_d * w_d), w = {.6,.4,.15,.05} for d = 1..4
             // corner: 2/3/4/5 points at d=1..4; centre: 4/8/12/16 (weights of b30dacc)
             {9, {0, 0}, 2.625f}, {19, {9, 9}, 5.1f}}) {
        Position pos(size); REQUIRE(pos.play(Move::place(p)).ok());
        const Position before = pos;
        const float black = go::evaluatePosition(pos, Stone::Black);
        CHECK(std::isfinite(black) && std::abs(black - expected) < 1e-5f);
        CHECK(std::abs(black + go::evaluatePosition(pos, Stone::White)) < 1e-5f);
        CHECK(go::evaluatePosition(pos, Stone::Black) == black);
        CHECK(samePosition(pos, before));
    }
    // Equal mirrored material/influence cancel; one White atari group gives
    // +15 to Black and -15 to White, so the evaluator stays zero-sum (F06).
    const auto atari = replay("B9 A9").position();
    const auto before = atari;
    const float b = go::evaluatePosition(atari, Stone::Black);
    const float w = go::evaluatePosition(atari, Stone::White);
    CHECK(std::abs(b + w) < 1e-5f);
    CHECK(b > 0 && w < 0 && samePosition(atari, before));
    const auto balanced = replay("A9 J1").position();
    CHECK(std::abs(go::evaluatePosition(balanced, Stone::Black)) < 1e-5f);
}

int legalPlacements(const Position& pos)
{
    int count = 0;
    for (int r = 0; r < pos.board().size(); ++r) for (int c = 0; c < pos.board().size(); ++c)
        count += pos.isLegal(Move::place({r, c}));
    return count;
}

// Legal placements that are not the mover's own eye (every neighbour is a
// friendly stone). The AI never fills those (F01), so they are not "useful".
int usefulPlacements(const Position& pos)
{
    const Board& b = pos.board();
    int count = 0;
    for (int r = 0; r < b.size(); ++r) for (int c = 0; c < b.size(); ++c) {
        bool ownEye = true;
        for (Point n : b.neighbors({r, c})) ownEye = ownEye && b.at(n) == pos.toMove();
        count += !ownEye && pos.isLegal(Move::place({r, c}));
    }
    return count;
}

void aiLegality()
{
    const auto suicideTrap = replay("pass B9 pass A8").position();
    const auto k = ko().position();
    for (AIDifficulty diff : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Hard}) {
        for (const auto& pos : {Position(9), suicideTrap, k}) {
            const Position before = pos;
            const Move m = chooseAIMove(pos, diff);
            CHECK(!m.isPass() && pos.isLegal(m));
            CHECK(samePosition(pos, before));
            Position next = pos; CHECK(next.play(m).ok()); invariants(next);
        }
    }
    // A legal 2x2 position with two eyes: Black cannot fill either eye;
    // neither placement is legal, so the AI must pass rather than choose
    // an occupied or suicidal intersection. Establish the precondition.
    Position blocked(2);
    for (Move m : {Move::pass(), Move::place({0, 1}), Move::pass(), Move::place({1, 0})}) REQUIRE(blocked.play(m).ok());
    REQUIRE(legalPlacements(blocked) == 0);
    for (auto diff : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Hard}) {
        const auto m = chooseAIMove(blocked, diff);
        CHECK(m.isPass() && blocked.isLegal(m));
    }
    for (int i = 0; i < 8; ++i) CHECK(suicideTrap.isLegal(chooseAIMove(suicideTrap, AIDifficulty::Easy)));
}

void aiCapture()
{
    const auto game = captureFixture();
    REQUIRE(game.board().libertyCount({4, 4}) == 1);
    for (AIDifficulty diff : {AIDifficulty::Medium, AIDifficulty::Hard}) {
        const Position before = game.position();
        const Move m = chooseAIMove(before, diff);
        Position next = before;
        const auto result = next.play(m);
        CHECK(m == move("F5"));
        CHECK(result.ok() && samePoints(result.captured, {{4, 4}}));
        CHECK(next.capturesBy(Stone::Black) == 1 && next.board().at({4, 4}) == Stone::Empty);
        CHECK(samePosition(game.position(), before));
        invariants(next);
    }
}

void aiCancellation()
{
    const Position pos(19); const Position before = pos;
    const auto stopped = std::make_shared<std::atomic<bool>>(true);
    auto start = Clock::now();
    const auto immediate = chooseAIMove(pos, AIDifficulty::Hard, stopped);
    CHECK(pos.isLegal(immediate));
    CHECK(Clock::now() - start < 5s);
    const auto flag = std::make_shared<std::atomic<bool>>(false);
    std::promise<void> entered;
    auto ready = entered.get_future();
    auto worker = std::async(std::launch::async, [&, flag] {
        entered.set_value();
        return chooseAIMove(pos, AIDifficulty::Hard, flag);
    });
    REQUIRE(ready.wait_for(5s) == std::future_status::ready);
    // The handshake proves worker startup; no assertion assumes that the
    // scheduler has already reached a particular internal search node.
    std::this_thread::sleep_for(20ms);
    start = Clock::now(); flag->store(true);
    const auto status = worker.wait_for(5s);
    CHECK(status == std::future_status::ready);
    if (status == std::future_status::ready) CHECK(pos.isLegal(worker.get()));
    CHECK(Clock::now() - start < 5s);
    CHECK(samePosition(pos, before));
    std::cout << "  cooperative stop elapsed ms="
              << std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count() << '\n';
}

void aiSelfPlay()
{
    // Medium has fixed row-major tie breaks and no wall-clock-dependent
    // cutoff. No injected passes or artificial success on hitting the cap.
    for (int size : {2, 9}) {
        Game game(config(size));
        const auto deadline = Clock::now() + 45s;
        int plies = 0;
        // On 2x2 there are at most 3^4 board arrangements; superko permits
        // fewer than 81 placements. At most one pass can separate placements
        // without ending the game, giving a rigorous 164-ply upper bound.
        // On 9x9 use a practical regression bound, not a termination proof.
        const int cap = size == 2 ? 164 : 4 * game.board().area();
        while (game.phase() == Phase::Playing && plies < cap && Clock::now() < deadline) {
            const auto before = game.position();
            const Move m = chooseAIMove(before, AIDifficulty::Medium);
            REQUIRE(before.isLegal(m));
            // F01: the AI passes when only its own eyes are left, or when the
            // opponent has just passed (it then passes only while ahead).
            const bool answeredPass = before.lastMove() && before.lastMove()->isPass();
            if (m.isPass()) CHECK(usefulPlacements(before) == 0 || answeredPass);
            const auto result = game.play(m); REQUIRE(result.ok());
            CHECK(result.player == before.toMove());
            invariants(game.position());
            ++plies;
        }
        std::cout << "  self-play size=" << size << " plies=" << plies
                  << " passes=" << game.position().consecutivePasses()
                  << " phase=" << static_cast<int>(game.phase()) << '\n';
        CHECK(plies < cap && Clock::now() < deadline);
        CHECK(game.phase() == Phase::Scoring && game.position().consecutivePasses() == 2);
        if (game.phase() == Phase::Scoring) {
            const auto score = game.score();
            CHECK(std::isfinite(score.blackTotal) && std::isfinite(score.whiteTotal));
            CHECK(game.acceptScore() && game.phase() == Phase::Finished);
            CHECK(sameScore(score, game.score()));
        }
    }
}

std::optional<Move> waitDecision(AIPlayer& ai)
{
    const auto deadline = Clock::now() + 5s;
    while (Clock::now() < deadline) {
        if (auto m = ai.takeDecision()) return m;
        std::this_thread::sleep_for(1ms);
    }
    CHECK(false && "AI decision exceeded five seconds");
    ai.cancel();
    return std::nullopt;
}

void backgroundAI()
{
    AIPlayer ai;
    CHECK(!ai.isThinking() && !ai.takeDecision()); ai.cancel();
    for (auto diff : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Hard}) {
        Position pos = captureFixture().position(); const Position before = pos;
        ai.requestMove(pos, diff); CHECK(ai.isThinking());
        // requestMove owns a value snapshot. Mutating the caller is safe.
        REQUIRE(pos.play(move("F5")).ok());
        const auto decision = waitDecision(ai);
        if (decision) CHECK(before.isLegal(*decision));
        CHECK(!ai.isThinking() && !ai.takeDecision() && !ai.takeDecision());
    }
    ai.requestMove(Position(19), AIDifficulty::Hard);
    auto start = Clock::now();
    (void)ai.takeDecision(); // either ready or pending is allowed
    CHECK(Clock::now() - start < 500ms);
    start = Clock::now(); ai.cancel(); ai.cancel();
    CHECK(Clock::now() - start < 500ms);
    CHECK(!ai.isThinking() && !ai.takeDecision());
    Position latest(2);
    for (Move m : {Move::pass(), Move::place({0, 1}), Move::pass(), Move::place({1, 0})}) REQUIRE(latest.play(m).ok());
    REQUIRE(legalPlacements(latest) == 0);
    ai.requestMove(Position(19), AIDifficulty::Hard);
    ai.requestMove(latest, AIDifficulty::Medium); // replacement must discard an old placement result
    const auto replacement = waitDecision(ai);
    CHECK(replacement && replacement->isPass() && latest.isLegal(*replacement));
    CHECK(!ai.takeDecision() && !ai.isThinking());
    start = Clock::now();
    {
        AIPlayer scoped;
        scoped.requestMove(Position(19), AIDifficulty::Hard);
    }
    // Generous bound covers cooperative unwinding and machine scheduling;
    // strict sub-100ms destructor guarantees cannot be assumed for std::async.
    CHECK(Clock::now() - start < 5s);
    for (int i = 0; i < 3; ++i) {
        const Position pos(3);
        ai.requestMove(pos, AIDifficulty::Medium);
        const auto m = waitDecision(ai);
        CHECK(m && pos.isLegal(*m));
        CHECK(!ai.isThinking() && !ai.takeDecision());
    }
}

void lifecycle()
{
    Sandbox box;
    auto cfg = config(13); cfg.mode = GameMode::PlayerVsAI; cfg.humanColor = Stone::White;
    cfg.difficulty = Difficulty::Easy; cfg.komi = 5.5;
    Game game(cfg);
    CHECK(game.isAITurn() && game.playerLabel(Stone::White) == "You (White)");
    CHECK(game.playerLabel(Stone::Black) == "AI Easy (Black)");
    const auto aiMove = chooseAIMove(game.position(), AIDifficulty::Medium);
    REQUIRE(game.play(aiMove).ok());
    CHECK(!game.isAITurn());
    REQUIRE(game.play(Move::pass()).ok());
    const Game saved = game;
    REQUIRE(saveToFile(box.file().string(), game));
    game.reset();
    CHECK(sameGame(game, Game(cfg)));
    REQUIRE(loadFromFile(box.file().string(), game));
    CHECK(sameGame(game, saved));
    CHECK(game.undoTurn() == 1 && game.toMove() == Stone::White);
    CHECK(game.redoTurn() == 1 && sameGame(game, saved));
    REQUIRE(game.play(Move::pass()).ok());
    CHECK(game.phase() == Phase::Scoring && !game.isAITurn());
    REQUIRE(saveToFile(box.file("score.gosave").string(), game));
    const Game scoring = game;
    REQUIRE(game.acceptScore());
    CHECK(game.phase() == Phase::Finished);
    game.reset(); CHECK(sameGame(game, Game(cfg)));
    REQUIRE(loadFromFile(box.file("score.gosave").string(), game));
    CHECK(sameGame(game, scoring));
    REQUIRE(game.resumePlay());
    CHECK(game.phase() == Phase::Playing && game.position().consecutivePasses() == 0);
    game.reset();
    REQUIRE(saveToFile(box.file("empty.gosave").string(), game));
    Game other; REQUIRE(loadFromFile(box.file("empty.gosave").string(), other));
    CHECK(sameGame(game, other));
}

struct Test { const char* name; void (*run)(); };
const Test tests[] = {
    {"Coordinates", coordinates}, {"Place on empty intersection", emptyIntersection},
    {"Occupied intersection rejected", occupiedIntersection}, {"Single stone capture", singleCapture},
    {"Multiple group capture", multipleGroups}, {"Connected group capture", connectedCapture},
    {"Suicide rejected", suicide}, {"Capture is not suicide", captureNotSuicide},
    {"Ko rejected", koRejected}, {"Pass and scoring entry", passScoring},
    {"Move resets pass count", resetsPasses}, {"Undo and redo", undoRedo},
    {"Undo restores ko state", undoKo}, {"Undo leaves scoring", undoScoring},
    {"AI exchange undo", aiExchangeUndo}, {"Resume and accept score", resumeAccept},
    {"Area scoring", areaScoring}, {"Dead stone marking", deadStones},
    {"Save/load round trip", saveRoundTrip}, {"Save/load scoring state", saveScoring},
    {"Malformed saves", malformedSaves}, {"Save files", saveFiles},
    {"Settings persistence", settingsPersistence}, {"Evaluator basics", evaluatorBasics},
    {"AI legality", aiLegality}, {"AI finds capture", aiCapture},
    {"AI cancellation", aiCancellation}, {"AI self-play finishes", aiSelfPlay},
    {"Background AI player", backgroundAI}, {"Start, play, reset, save, load", lifecycle}
};
static_assert(std::size(tests) == 30);
} // namespace

int main(int argc, char** argv)
{
    std::cout << std::unitbuf;
    int selected = 0;
    if (argc > 2) { std::cerr << "Usage: game_tests [1..30]\n"; return 2; }
    if (argc == 2) {
        try {
            std::size_t used = 0;
            selected = std::stoi(argv[1], &used);
            if (used != std::string(argv[1]).size() || selected < 1 || selected > 30) throw std::invalid_argument("id");
        } catch (...) { std::cerr << "Scenario must be 1..30\n"; return 2; }
    }
    int ran = 0, failedCases = 0;
    for (int i = 0; i < 30; ++i) {
        if (selected && selected != i + 1) continue;
        context = std::to_string(i + 1) + ": " + tests[i].name;
        std::cout << "[RUN] " << context << '\n';
        const int oldChecks = checks, oldFailures = failures;
        const auto start = Clock::now();
        try { tests[i].run(); }
        catch (const std::exception& e) { ++failures; std::cout << "  EXCEPTION: " << e.what() << '\n'; }
        catch (...) { ++failures; std::cout << "  EXCEPTION: unknown\n"; }
        const bool passed = failures == oldFailures;
        ++ran; failedCases += !passed;
        std::cout << (passed ? "[PASS] " : "[FAIL] ") << i + 1 << ": " << tests[i].name
                  << " checks=" << checks - oldChecks << " failures=" << failures - oldFailures
                  << " ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count() << '\n';
    }
    std::cout << "SUMMARY: " << ran - failedCases << '/' << ran << " scenarios passed; "
              << checks << " checks; " << failures << " failures\n";
    return failures ? 1 : 0;
}
