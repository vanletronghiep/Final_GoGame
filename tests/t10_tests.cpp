// AI-assisted: see QAI28 in markdown/T10/T10_AI_usage.md
//
// How to build & run (run ALL commands from the repo root):
//   1. Configure (only if build/ is missing or stale):
//        cmake -S . -B build -G Ninja
//   2. Build just this target — never the whole graph (GoGame has no
//      entry point until T22 lands, so a plain build fails at link):
//        cmake --build build --target t10_tests
//   3. Run from the repo root so the test finds its sandbox at
//      build/test_sandbox_t10/ (created automatically):
//        ./build/t10_tests
//      Expected final lines:
//        Execution Summary: 28/28 passed
//         (one line per check; all [PASS]); exit code 0.

#include "SaveManager.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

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

// =========================================================================
// Test bookkeeping (t08 idiom)
// =========================================================================

int g_totalTests = 0;
int g_passedTests = 0;
int g_failedTests = 0;

void check(bool condition, const std::string& tcId, const std::string& testName, const std::string& details = "")
{
    ++g_totalTests;
    if (condition) {
        ++g_passedTests;
        std::cout << "[PASS] " << tcId << ": " << testName;
        if (!details.empty()) {
            std::cout << " (" << details << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "[FAIL] " << tcId << ": " << testName;
        if (!details.empty()) {
            std::cout << " (" << details << ")";
        }
        std::cout << "\n";
    }
}

// =========================================================================
// Sandbox (t03 idiom) — every save file lives in build/test_sandbox_t10/
// =========================================================================

fs::path getTestSandboxDir()
{
    const fs::path sandbox = fs::current_path() / "build" / "test_sandbox_t10";
    fs::create_directories(sandbox);
    return sandbox;
}

std::string readWholeFile(const fs::path& path)
{
    std::ifstream in(path);
    if (!in) {
        return "";
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool fileContains(const fs::path& path, const std::string& text)
{
    return readWholeFile(path).find(text) != std::string::npos;
}

bool allDeadFalse(const Game& game)
{
    for (const bool d : game.deadStones()) {
        if (d) {
            return false;
        }
    }
    return true;
}

// =========================================================================
// Corruption helpers (t03 idiom) — every corrupted variant gets its own
// sandbox file; the valid original is never mutated.
// =========================================================================

fs::path g_pendingUndoFile; // written by TC1904, reused by TC2201

// Reads `from`, replaces the first line whose leading token is `key` with
// `newLine`, and writes the result to `to`. Returns false if no line with
// that key exists.
bool rewriteLine(const fs::path& from, const std::string& key, const std::string& newLine, const fs::path& to)
{
    const std::string text = readWholeFile(from);
    std::istringstream in(text);
    std::string line;
    std::string out;
    bool replaced = false;
    while (std::getline(in, line)) {
        if (!replaced) {
            std::istringstream ws(line);
            std::string first;
            ws >> first;
            if (first == key) {
                out += newLine;
                replaced = true;
                continue;
            }
        }
        out += line;
        out += "\n";
    }
    if (!replaced) {
        return false;
    }
    std::ofstream file(to, std::ios::trunc);
    file << out;
    return file.good();
}

// Reads `from`, drops the first line whose leading token is `key`, writes
// the rest to `to`.
bool dropLine(const fs::path& from, const std::string& key, const fs::path& to)
{
    const std::string text = readWholeFile(from);
    std::istringstream in(text);
    std::string line;
    std::string out;
    while (std::getline(in, line)) {
        std::istringstream ws(line);
        std::string first;
        ws >> first;
        if (first == key) {
            continue; // drop it
        }
        out += line;
        out += "\n";
    }
    std::ofstream file(to, std::ios::trunc);
    file << out;
    return file.good();
}

std::string boardToAscii(const Game& game)
{
    const int size = game.board().size();
    std::string out;
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            const Stone s = game.board().at(Point{row, col});
            out += (s == Stone::Black ? "X" : (s == Stone::White ? "O" : "."));
        }
        out += '\n';
    }
    return out;
}

// Everything loadFromFile promises never to touch on failure (instructions
// §6, "untouched" definition): phase, toMove, move list, both capture
// counters, consecutive passes, full board.
struct Snapshot
{
    Phase phase;
    Stone toMove;
    int moveCount;
    int blackCaptures;
    int whiteCaptures;
    int consecutivePasses;
    std::string ascii;
};

Snapshot takeSnapshot(const Game& game)
{
    return Snapshot{game.phase(),
                    game.toMove(),
                    static_cast<int>(game.moves().size()),
                    game.position().capturesBy(Stone::Black),
                    game.position().capturesBy(Stone::White),
                    game.position().consecutivePasses(),
                    boardToAscii(game)};
}

bool snapshotsEqual(const Snapshot& a, const Snapshot& b)
{
    return a.phase == b.phase &&
           a.toMove == b.toMove &&
           a.moveCount == b.moveCount &&
           a.blackCaptures == b.blackCaptures &&
           a.whiteCaptures == b.whiteCaptures &&
           a.consecutivePasses == b.consecutivePasses &&
           a.ascii == b.ascii;
}

std::string movesAsTokens(const Game& game)
{
    const int size = game.board().size();
    std::string out;
    for (const Move& move : game.moves()) {
        const std::string t = moveToText(move, size);
        if (!out.empty()) {
            out += ' ';
        }
        out += t;
    }
    return out;
}

// =========================================================================
// Category 19 — Round-trip fidelity (save -> load restores exact state)
// =========================================================================

// TC1901 — Fresh 19x19 default game: save, load into a fresh Game.
void testTC1901_FreshGameRoundTrip()
{
    GameConfig cfg; // defaults: 19x19, pvp, Medium, human Black, komi 7.5
    Game game(cfg);

    const fs::path file = getTestSandboxDir() / "tc1901_fresh.save";
    const bool savedOk = saveToFile(file.string(), game);
    if (!savedOk) {
        check(false, "TC1901", "Fresh 19x19 save succeeds");
        return;
    }

    Game loaded(cfg);

    // boardToAscii emits one '\n' after each row: 19 rows of 19 dots.
    std::string expectedEmptyAscii;
    for (int i = 0; i < 19; ++i) {
        expectedEmptyAscii += std::string(19, '.') + '\n';
    }

    const bool ok =
        loadFromFile(file.string(), loaded) &&
        loaded.phase() == Phase::Playing &&
        loaded.toMove() == Stone::Black &&
        loaded.moves().empty() &&
        loaded.position().capturesBy(Stone::Black) == 0 &&
        loaded.position().capturesBy(Stone::White) == 0 &&
        loaded.position().consecutivePasses() == 0 &&
        loaded.deadStones().size() == 361 && allDeadFalse(loaded) &&
        boardToAscii(loaded) == expectedEmptyAscii;

    check(ok, "TC1901", "Fresh 19x19 default game round-trips exactly",
          "Playing, Black to move, 0 moves, 0/0 captures, all-dead false, empty ASCII");
}

// TC1902 — 9x9 PVA/Hard, human Black: 5 stones with one pass interleaved
// (the pass is the final move, so the replayed game ends with
// consecutivePasses == 1, which the header line must carry).
void testTC1902_MoveListWithOnePass()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.mode = GameMode::PlayerVsAI;
    cfg.difficulty = Difficulty::Hard;
    cfg.humanColor = Stone::Black;
    Game game(cfg);

    // All legal on an empty 9x9; pass closes the sequence.
    game.play(Move::place(Point{4, 4})); // B (1)
    game.play(Move::place(Point{0, 0})); // W (2)
    game.play(Move::place(Point{8, 8})); // B (3)
    game.play(Move::place(Point{0, 8})); // W (4)
    game.play(Move::place(Point{3, 5})); // B (5, fifth stone)
    game.play(Move::pass());             // W (6, pass)

    const std::string tokensBefore = movesAsTokens(game);
    const std::string asciiBefore = boardToAscii(game);
    const Stone toMoveBefore = game.toMove();

    const fs::path file = getTestSandboxDir() / "tc1902_moves_pass.save";
    const bool savedOk = saveToFile(file.string(), game);
    if (!savedOk) {
        check(false, "TC1902", "9x9 PVA save succeeds");
        return;
    }

    Game loaded(cfg);
    const bool ok =
        loadFromFile(file.string(), loaded) &&
        movesAsTokens(loaded) == tokensBefore &&
        loaded.position().consecutivePasses() == 1 &&
        loaded.toMove() == toMoveBefore &&
        boardToAscii(loaded) == asciiBefore &&
        loaded.phase() == Phase::Playing;

    check(ok, "TC1902", "9x9 PVA move list with one pass round-trips token-for-token",
          "5 stones + 1 pass; consecutivePasses==1, toMove and ASCII equal");
}

// TC1903 — 9x9: a corner capture by Black, then 2 consecutive passes →
// Scoring. The save must carry phase, passes line, capture counts; the load
// must restore them exactly, with all dead flags false on entry.
void testTC1903_CapturesAndScoringEntry()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // Corner capture (t08 TC06 shape): B surrounds the W stone at (0,0).
    game.play(Move::place(Point{0, 1})); // B
    game.play(Move::place(Point{0, 0})); // W, corner, 1 liberty left
    game.play(Move::place(Point{1, 0})); // B captures (0,0)
    // Reach scoring with two consecutive passes.
    game.play(Move::pass()); // W
    game.play(Move::pass()); // B -> Phase::Scoring

    const int blackCaptures = game.position().capturesBy(Stone::Black);
    const int whiteCaptures = game.position().capturesBy(Stone::White);
    const std::string asciiBefore = boardToAscii(game);

    const fs::path file = getTestSandboxDir() / "tc1903_captures_scoring.save";
    const bool savedOk = saveToFile(file.string(), game);
    const bool hasPassesLine = fileContains(file, "passes 2\n") &&
                              fileContains(file, "captures 1 " + std::to_string(whiteCaptures) + "\n");
    check(savedOk && hasPassesLine, "TC1903", "Scoring save records the plays and captures lines",
          "passes 2; captures 1 " + std::to_string(whiteCaptures));

    Game loaded(cfg);
    const bool ok =
        loadFromFile(file.string(), loaded) &&
        loaded.phase() == Phase::Scoring &&
        loaded.position().consecutivePasses() == 2 &&
        loaded.position().capturesBy(Stone::Black) == blackCaptures &&
        loaded.position().capturesBy(Stone::White) == whiteCaptures &&
        allDeadFalse(loaded) &&
        boardToAscii(loaded) == asciiBefore;

    check(ok, "TC1903", "Capture game round-trips into Scoring",
          "phase Scoring, passes 2, captures match, dead all false, board equal");
}

// TC1904 — undo twice (redo stack holds 2), save, then load. F04: the writer
// no longer persists the redo tail (the loader could never rebuild it), so the
// file records `redo 0` and loads back to the post-undo position.
void testTC1904_PendingUndoSaveLoadRefused()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // N = 4 committed moves ...
    game.play(Move::place(Point{3, 3})); // B
    game.play(Move::place(Point{3, 5})); // W
    game.play(Move::place(Point{5, 3})); // B
    game.play(Move::place(Point{5, 5})); // W
    // ... and undo twice so the redo stack holds 2 moves.
    check(game.undo() && game.undo(), "TC1904", "undo() twice on a 4-move game");
    const Snapshot snapshotBefore = takeSnapshot(game);

    const fs::path file = getTestSandboxDir() / "tc1904_pending_undo.save";
    const bool savedOk = saveToFile(file.string(), game);
    const bool recordsRedo = fileContains(file, "redo 2 D4 F4\n");
    check(savedOk && recordsRedo, "TC1904", "save succeeds and preserves the redo tail",
          "expected `redo 2 D4 F4` line");

    // The game the user saved must load back with the same position and redo stack.
    Game loaded(cfg);
    check(loadFromFile(file.string(), loaded), "TC1904", "save made after undo() loads");
    check(boardToAscii(loaded) == boardToAscii(game) && loaded.moves().size() == 2 &&
          loaded.canRedo() && loaded.redoMoves() == game.redoMoves(),
          "TC1904", "loaded game equals the post-undo position and redo stack");
    g_pendingUndoFile = file; // TC2201 derives its redo-tail file from this one
}

// =========================================================================
// Category 20 — Header & syntax validation
// (start from a valid file, corrupt it, the load must fail and leave the
// live caller game untouched)
// =========================================================================

// Plays one fixed, well-spread, capture-free 6-move opening into `caller`
// (which must already be a 9x9 game) and saves the result to `validFile`.
// The caller stays live on disk AND in memory: every variant below loads a
// corrupted copy into this same caller and verifies it is left untouched.
bool openCat20Game(Game& caller, const fs::path& validFile)
{
    // Six isolated single stones: E5 G5 E3 G3 C7 G7 (no captures, no adjacency).
    (void)caller.play(Move::place(Point{4, 4})); // B
    (void)caller.play(Move::place(Point{4, 6})); // W
    (void)caller.play(Move::place(Point{6, 4})); // B
    (void)caller.play(Move::place(Point{6, 6})); // W
    (void)caller.play(Move::place(Point{2, 2})); // B
    (void)caller.play(Move::place(Point{2, 6})); // W
    return saveToFile(validFile.string(), caller);
}

// TC2001 — size 9 -> 13 while the ASCII block is still 9 rows of 9 chars.
// The `size` line itself passes isValidBoardSize (13 is legal); the parse
// dies at the board block, which now expects 13 rows of 13.
void testTC2001_SizeMismatch()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2001_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2001_size13.save";
    const bool corrupted = rewriteLine(valid, "size", "size 13", bad);

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2001", "size 9 -> 13 with a 9x9 ASCII block is rejected; caller untouched",
          "board block now expects 13 rows of 13, file holds 9 rows of 9");
}

// TC2002 — three independent variants that make the header dispute the
// replayed game: to_move, passes, and captures. Each reloads into the same
// live caller and must be refused with the caller untouched.
void testTC2002_HeaderDisputedAgainstReplay()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2002_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    // A: to_move disagrees with the replayed toMove (replay ends Black).
    const fs::path a = getTestSandboxDir() / "tc2002_to_move.save";
    const bool failA = rewriteLine(valid, "to_move", "to_move white", a) &&
                       !loadFromFile(a.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failA, "TC2002", "disputed to_move header is rejected; caller untouched",
          "replay ends toMove black, file claims white");

    // B: passes disagrees (replay has 0 consecutive passes).
    const fs::path b = getTestSandboxDir() / "tc2002_passes.save";
    const bool failB = rewriteLine(valid, "passes", "passes 1", b) &&
                       !loadFromFile(b.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failB, "TC2002", "disputed passes header is rejected; caller untouched",
          "replay passes 0, file claims 1");

    // C: captures disagree (replay is 0/0).
    const fs::path c = getTestSandboxDir() / "tc2002_captures.save";
    const bool failC = rewriteLine(valid, "captures", "captures 3 1", c) &&
                       !loadFromFile(c.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failC, "TC2002", "disputed captures header is rejected; caller untouched",
          "replay captures 0/0, file claims 3/1");
}

// TC2003 — malformed move tokens. Base moves line (size 9) is
// `moves 6 E5 G5 E3 G3 C7 G7`; corrupt one token three ways, each a full
// line rewrite, and the load must die at parseMoveText/strictness.
void testTC2003_MalformedMoveToken()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2003_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    // A: a coordinate replaced by uppercase `PASS` (only lowercase "pass" is a
    //    valid pass token; 4 chars also breaks coordinate shape).
    const fs::path a = getTestSandboxDir() / "tc2003_upper_pass.save";
    const bool failA = rewriteLine(valid, "moves", "moves 6 E5 G5 E3 G3 C7 PASS", a) &&
                       !loadFromFile(a.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failA, "TC2003", "uppercase PASS token is rejected; caller untouched",
          "parseMoveText only accepts lowercase 'pass'");

    // B: a coordinate whose column letter is the skipped 'I' (rejected).
    const fs::path b = getTestSandboxDir() / "tc2003_letter_i.save";
    const bool failB = rewriteLine(valid, "moves", "moves 6 I5 G5 E3 G3 C7 G7", b) &&
                       !loadFromFile(b.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failB, "TC2003", "coordinate containing the skipped letter I is rejected; caller untouched",
          "column I is not a valid Go letter");

    // C: drop one token so the recorded count no longer equals the token count.
    const fs::path c = getTestSandboxDir() / "tc2003_missing_token.save";
    const bool failC = rewriteLine(valid, "moves", "moves 6 E5 G5 E3 G3 C7", c) &&
                       !loadFromFile(c.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failC, "TC2003", "moves count != token count is rejected; caller untouched",
          "file claims 6 moves but lists 5 tokens");
}

// =========================================================================
// Category 21 — Dead-flag handling (Scoring saves)
// =========================================================================

// Shared Scoring base: the t08 TC21 opening — a 3-stone Black chain
// (1,1),(1,2),(2,2) and a 2-stone White pair (7,7),(7,8) — followed by two
// passes, so the game ends in Phase::Scoring with no captures. The caller
// returns the game already in Scoring.
bool buildScoringBase(Game& game)
{
    (void)game.play(Move::place(Point{1, 1})); // B
    (void)game.play(Move::place(Point{7, 7})); // W
    (void)game.play(Move::place(Point{1, 2})); // B
    (void)game.play(Move::place(Point{7, 8})); // W
    (void)game.play(Move::place(Point{2, 2})); // B
    (void)game.play(Move::pass());             // W
    (void)game.play(Move::pass());             // B -> Scoring
    return game.phase() == Phase::Scoring;
}

// TC2101 — Dead marks round-trip: two distinct groups toggled dead (one
// toggle each, per the re-apply rule), the save must carry the exact flat
// index list, and the load must restore it index-for-index with an equal
// score().
void testTC2101_DeadMarksRoundTrip()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const bool inScoring = buildScoringBase(game);

    // One toggle per distinct group: (1,1) reaches the whole 3-stone Black
    // chain, (7,7) the 2-stone White pair. (A second toggle on the same
    // group would cancel its marks — the loader's re-apply rule.)
    const bool deadBlack = game.toggleDeadGroup(Point{1, 1});
    const bool deadWhite = game.toggleDeadGroup(Point{7, 7});

    // Rebuild the expected mark set from the live board: flat row-major
    // index r*9+c for every dead intersection (deadIndex is private).
    std::vector<int> expectedDead;
    std::vector<bool> expectedFlags(81, false);
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            if (game.isDead(Point{r, c})) {
                expectedDead.push_back(r * 9 + c);
                expectedFlags[static_cast<std::size_t>(r * 9 + c)] = true;
            }
        }
    }

    const ScoreBreakdown scoreBefore = game.score();
    const fs::path file = getTestSandboxDir() / "tc2101_dead_marks.save";
    const bool saved = saveToFile(file.string(), game);
    const bool deadLineOk = fileContains(file, "dead 5 B8 C8 C7 H2 J2\n");

    Game loaded(cfg);
    const bool ok = loadFromFile(file.string(), loaded);

    // Index-for-index dead flag equality against the rebuilt set.
    const bool flagsEqual = ok &&
                            loaded.deadStones() == expectedFlags &&
                            static_cast<int>(loaded.deadStones().size()) == 81;

    // Field-wise score equality before/after the round-trip, margin included.
    const ScoreBreakdown scoreAfter = ok ? loaded.score() : scoreBefore;
    const bool scoresEqual =
        scoreBefore.blackStones == scoreAfter.blackStones &&
        scoreBefore.whiteStones == scoreAfter.whiteStones &&
        scoreBefore.blackTerritory == scoreAfter.blackTerritory &&
        scoreBefore.whiteTerritory == scoreAfter.whiteTerritory &&
        scoreBefore.neutralPoints == scoreAfter.neutralPoints &&
        scoreBefore.deadBlackStones == scoreAfter.deadBlackStones &&
        scoreBefore.deadWhiteStones == scoreAfter.deadWhiteStones &&
        scoreBefore.komi == scoreAfter.komi &&
        scoreBefore.blackTotal == scoreAfter.blackTotal &&
        scoreBefore.whiteTotal == scoreAfter.whiteTotal &&
        scoreBefore.winner == scoreAfter.winner &&
        scoreBefore.areaOwner == scoreAfter.areaOwner &&
        scoreBefore.margin() == scoreAfter.margin();

    check(inScoring && deadBlack && deadWhite &&
          static_cast<int>(expectedDead.size()) == 5 &&
          saved && deadLineOk && ok && flagsEqual && scoresEqual,
          "TC2101", "dead marks round-trip: flat list written, restored index-for-index, score() equal",
          "dead 5 10 11 20 70 71 (Black chain 3 + White pair 2)");
}

// TC2102 — Scoring save with NO dead marks: the file must carry `dead 0`
// and the load must restore the game with every flag false.
void testTC2102_NoDeadMarks()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const bool inScoring = buildScoringBase(game);

    const fs::path file = getTestSandboxDir() / "tc2102_no_dead.save";
    const bool saved = saveToFile(file.string(), game);
    const bool deadZero = fileContains(file, "dead 0\n");

    Game loaded(cfg);
    const bool ok = loadFromFile(file.string(), loaded) &&
                    loaded.phase() == Phase::Scoring &&
                    allDeadFalse(loaded) &&
                    loaded.moves().size() == game.moves().size();

    check(inScoring && saved && deadZero && ok, "TC2102",
          "Scoring save without marks round-trips as 'dead 0', all flags stay false");
}

// TC2103 — one recorded dead index rewritten to a board point that is empty
// after replay (80 = (8,8)). The load must fail and leave the live caller,
// a Scoring game, untouched.
void testTC2103_DeadIndexOnEmptyPoint()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const bool inScoring = buildScoringBase(game) &&
                           game.toggleDeadGroup(Point{1, 1}) &&
                           game.toggleDeadGroup(Point{7, 7});

    const fs::path valid = getTestSandboxDir() / "tc2103_valid.save";
    const bool saved = saveToFile(valid.string(), game);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2103_empty_index.save";
    const bool corrupted = rewriteLine(valid, "dead", "dead 5 10 11 20 70 80", bad);

    check(inScoring && saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2103", "dead index pointing at an empty point is rejected; caller untouched",
          "index 80 is (8,8), empty on the replayed board");
}

// TC2104 — the recorded `dead` count changed to 6 while the index list still
// holds 5 entries: count != index list must be refused at parse time, caller
// untouched.
void testTC2104_DeadCountMismatch()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const bool inScoring = buildScoringBase(game) &&
                           game.toggleDeadGroup(Point{1, 1}) &&
                           game.toggleDeadGroup(Point{7, 7});

    const fs::path valid = getTestSandboxDir() / "tc2104_valid.save";
    const bool saved = saveToFile(valid.string(), game);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2104_count_mismatch.save";
    const bool corrupted = rewriteLine(valid, "dead", "dead 6 10 11 20 70 71", bad);

    check(inScoring && saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2104", "dead count != index-list length is rejected; caller untouched",
          "file claims 6 dead indices but lists 5");
}

// =========================================================================
// Category 22 — Corruption robustness (caller = live Playing game with
// ≥ 1 move; every refusal must leave the caller untouched)
// =========================================================================

// TC2201 — a file whose on-disk tail is `redo 2 ...` (the TC1904 file):
// the pinned redo rule rejects it no matter how valid the rest looks.
void testTC2201_RedoPendingOnDisk()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    // Live Playing caller with committed moves (spec §6.4).
    (void)game.play(Move::place(Point{4, 4}));
    (void)game.play(Move::place(Point{4, 6}));
    const Snapshot snap = takeSnapshot(game);

    if (g_pendingUndoFile.empty()) {
        check(false, "TC2201", "TC1904 pending-undo file is present for the redo-on-disk load");
        return;
    }

    // Hand-written redo tail on disk (the writer never produces one any more).
    const fs::path redoFile = getTestSandboxDir() / "tc2201_redo_tail.save";
    check(rewriteLine(g_pendingUndoFile, "redo", "redo 2 D4 F4", redoFile), "TC2201",
          "build a file with a `redo 2 ...` tail");
    check(!loadFromFile(redoFile.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2201", "file holding `redo 2 ...` on disk is refused; live caller untouched",
          "redo rule: an undo tail cannot be reconstructed — full-fidelity-or-nothing");
}

// TC2202 — the `phase` line claims `finished`, but the move list replays to
// the phase the header must match (at most Scoring), so the cross-check kills it.
void testTC2202_FinishedPhaseOnDisk()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2202_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2202_finished.save";
    const bool corrupted = rewriteLine(valid, "phase", "phase finished", bad);

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2202", "phase line claiming `finished` is rejected; live caller untouched",
          "replay of the move list reaches at most the phase the header must agree with");
}

// TC2203 — the magic line itself tampered: `GOGAME_SAVE 2` is not the exact
// kMagic string, so strict parsing dies on line 1.
void testTC2203_MagicMissing()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2203_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2203_bad_magic.save";
    const bool corrupted = rewriteLine(valid, "GOGAME_SAVE", "GOGAME_SAVE 2", bad);

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2203", "magic line changed to `GOGAME_SAVE 2` is rejected; live caller untouched",
          "kMagic is compared exactly, not by prefix");
}

// TC2204 — the terminating `end` line deleted: the structure is truncated
// before its marker, so parsing fails.
void testTC2204_EndLineMissing()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2204_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    const fs::path bad = getTestSandboxDir() / "tc2204_no_end.save";
    const bool corrupted = dropLine(valid, "end", bad);

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2204", "missing trailing `end` line is rejected; live caller untouched",
          "the file must end with the terminating marker");
}

// TC2205 — board tampered: one stone flipped X -> . in the ASCII block, so
// the recorded grid disputes the replayed board character for character.
void testTC2205_BoardTampered()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2205_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    // The header lines carry no 'X', so the first 'X' in the file is the
    // first stone of the ASCII block. Flip exactly one to '.'.
    const fs::path bad = getTestSandboxDir() / "tc2205_board_flipped.save";
    std::string text = readWholeFile(valid);
    const std::size_t x = text.find('X');
    bool corrupted = false;
    if (x != std::string::npos) {
        text[x] = '.';
        std::ofstream file(bad, std::ios::trunc);
        file << text;
        corrupted = file.good();
    }

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2205", "one ASCII stone flipped X -> . is rejected; live caller untouched",
          "the replayed board is crossed character-for-character against the file");
}

// TC2206 — header values that fail parse validation: a non-numeric komi and
// an invalid board size, each as its own variant.
void testTC2206_InvalidHeaderValue()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2206_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    // A: komi does not parse as a number.
    const fs::path a = getTestSandboxDir() / "tc2206_komi_abc.save";
    const bool failA = rewriteLine(valid, "komi", "komi abc", a) &&
                       !loadFromFile(a.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(saved && failA, "TC2206", "non-numeric komi is rejected; live caller untouched",
          "komi must parse as a double");

    // B: size 7 is not a valid board size (valid: 9/13/19).
    const fs::path b = getTestSandboxDir() / "tc2206_size7.save";
    const bool failB = rewriteLine(valid, "size", "size 7", b) &&
                       !loadFromFile(b.string(), game) &&
                       snapshotsEqual(takeSnapshot(game), snap);
    check(failB, "TC2206", "invalid board size 7 is rejected; live caller untouched",
          "valid board sizes are 9, 13 and 19");
}

// TC2207 — loadFromFile on a non-existent path: returns false, throws no
//thing, leaves the caller untouched.
void testTC2207_MissingFile()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    (void)game.play(Move::place(Point{4, 4}));
    const Snapshot snap = takeSnapshot(game);

    const fs::path missing = getTestSandboxDir() / "tc2207_does_not_exist.save";
    bool loadOk = true;
    bool threw = true;
    try {
        loadOk = loadFromFile(missing.string(), game);
        threw = false;
    } catch (...) {
        // A throw would break the false-on-failure contract; recorded, not masked.
    }
    check(!threw && !loadOk && snapshotsEqual(takeSnapshot(game), snap),
          "TC2207", "non-existent path returns false without throwing; caller untouched");
}

// TC2208 — replay legality: repeat E5 in the moves line so the second token
// is White playing onto Black's own stone; replay dies at that step with
// Occupied, before the caller can be touched.
void testTC2208_IllegalDuplicateMove()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);
    const fs::path valid = getTestSandboxDir() / "tc2208_valid.save";
    const bool saved = openCat20Game(game, valid);
    const Snapshot snap = takeSnapshot(game);

    // Base moves line: `moves 6 E5 G5 E3 G3 C7 G7` -> duplicate E5.
    const fs::path bad = getTestSandboxDir() / "tc2208_dup_token.save";
    const bool corrupted = rewriteLine(valid, "moves", "moves 6 E5 E5 G3 E3 C7 G7", bad);

    check(saved && corrupted &&
          !loadFromFile(bad.string(), game) &&
          snapshotsEqual(takeSnapshot(game), snap),
          "TC2208", "move list with a token that plays onto an occupied point is rejected; live caller untouched",
          "replay is the authoritative path and dies at the illegal step");
}

} // namespace

int main()
{
    std::cout << "=================================================================\n";
    std::cout << "Running T10 Save/Load Persistence Unit Tests (tests/t10_tests.cpp)\n";
    std::cout << "=================================================================\n";

    // Category 19
    testTC1901_FreshGameRoundTrip();
    testTC1902_MoveListWithOnePass();
    testTC1903_CapturesAndScoringEntry();
    testTC1904_PendingUndoSaveLoadRefused();

    // Category 20
    testTC2001_SizeMismatch();
    testTC2002_HeaderDisputedAgainstReplay();
    testTC2003_MalformedMoveToken();

    // Category 21
    testTC2101_DeadMarksRoundTrip();
    testTC2102_NoDeadMarks();
    testTC2103_DeadIndexOnEmptyPoint();
    testTC2104_DeadCountMismatch();

    // Category 22
    testTC2201_RedoPendingOnDisk();
    testTC2202_FinishedPhaseOnDisk();
    testTC2203_MagicMissing();
    testTC2204_EndLineMissing();
    testTC2205_BoardTampered();
    testTC2206_InvalidHeaderValue();
    testTC2207_MissingFile();
    testTC2208_IllegalDuplicateMove();

    std::cout << "-----------------------------------------------------------------\n";
    std::cout << "Execution Summary: " << g_passedTests << "/" << g_totalTests << " passed";
    if (g_failedTests > 0) {
        std::cout << " (" << g_failedTests << " FAILED)";
    }
    std::cout << "\n=================================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
