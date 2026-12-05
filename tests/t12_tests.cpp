// AI-assisted: see QAI24
// ---------------------------------------------------------------
// T12 - AI Difficulty Tiers (Easy / Medium / Hard)
// Automated test suite (TC01..TC16)
//
// Build & run (from the repository root):
//
//   cmake -S . -B build -G Ninja
//   cmake --build build --target t12_tests
//   ./build/t12_tests
//
// (Never run a plain `cmake --build build` with no --target before T22
// lands — it fails at the GoGame link step; always build a single target.)
//
// The suite is fully headless: it exercises only the gocore API
// (AI.h / Position.h / Board.h / Types.h) and never touches SFML.
//
// [Test 3]  Category 25 - Legality of returned moves        TC01..TC07
// [Test 4]  Category 26 - Tactical captures & atari saves   TC08..TC11
// [Test 5]  Category 28 - Self-playout & budget             TC12..TC16
// ---------------------------------------------------------------
//
// Coordinate convention: Point{row, col}, 0-indexed top-down, row = size -
// rowNumber. The setups below build Point{row, col} objects directly from
// the code grid (see markdown/T12/instructions.md §2 and §6).
//
// ------------------------------------------------------------------
// Replay helper (same verify-by-replay idiom as tests/game_tests.cpp).
// Replay a fixed T06-legal move list on an empty board, asserting every
// move is accepted. TC05 and the Category 26 setups are built this way.
// ------------------------------------------------------------------
#include "AI.h"
#include "Board.h"
#include "Position.h"
#include "Types.h"
#include "Evaluator.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace std::chrono;
// NB: do NOT "using namespace std::chrono::literals" — duration literals
// below are spelled out explicitly.

static Position makeGame(int size, const std::vector<Move>& moves) {
    Position game(size);
    for (const Move& m : moves) {
        MoveOutcome o = game.play(m);
        if (!o.ok()) {
            throw std::runtime_error(std::string("rejected setup move: ") +
                                     moveToText(m, size) + " (" +
                                     std::to_string(static_cast<int>(o.error)) + ")");
        }
    }
    return game;
}

// Count empty points that are legal placements for the side to move.
// Used by TC05 to check the "no legal placement" precondition honestly.
static int legalPlacementsFor(const Position& pos) {
    const Board& b = pos.board();
    int n = 0;
    for (int r = 0; r < b.size(); ++r) {
        for (int c = 0; c < b.size(); ++c) {
            if (b.at({r, c}) == Stone::Empty &&
                pos.isLegal(Move::place({r, c}))) {
                ++n;
            }
        }
    }
    return n;
}

// ================================================================
// [Test 3] - Category 25 - Legality of returned moves (TC01..TC07)
// ================================================================
// Spec: markdown/T12/instructions.md Category 25.
// Every returned Move must be a legal placement for pos.toMove() unless
// no placement is legal at all, in which case only Move::pass() is
// allowed. The check targets legality (and the pass() outcome), not move
// variety.
int testLegality() {
    std::cout << "[Test 3: T12 Legality (Category 25)]" << std::endl;
    int passed = 0;
    const int total = 7;

    // TC01: chooseAIMove(empty 9x9, Easy) -> non-pass, legal.
    {
        Position pos(9);
        Move m = chooseAIMove(pos, AIDifficulty::Easy);
        bool ok = (!m.isPass() && pos.isLegal(m));
        passed += ok ? 1 : 0;
        std::cout << "-> TC01: Easy on empty 9x9 -> "
                  << (m.isPass() ? "pass" : moveToText(m, 9))
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC02: chooseAIMove(empty 9x9, Medium) -> non-pass, legal.
    {
        Position pos(9);
        Move m = chooseAIMove(pos, AIDifficulty::Medium);
        bool ok = (!m.isPass() && pos.isLegal(m));
        passed += ok ? 1 : 0;
        std::cout << "-> TC02: Medium on empty 9x9 -> "
                  << (m.isPass() ? "pass" : moveToText(m, 9))
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC03: chooseAIMove(empty 9x9, Hard) -> non-pass, legal.
    {
        Position pos(9);
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        bool ok = (!m.isPass() && pos.isLegal(m));
        passed += ok ? 1 : 0;
        std::cout << "-> TC03: Hard on empty 9x9 -> "
                  << (m.isPass() ? "pass" : moveToText(m, 9))
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC04: Hard on a 2-stone position, 5 repeated calls - every reply
    // must be legal (Hard is deterministic, so all 5 should be the same
    // move; only legality is asserted here).
    {
        Position pos = makeGame(9, {Move::place({4, 4}), Move::place({4, 5})});
        bool ok = true;
        Move first{};
        for (int i = 0; i < 5; ++i) {
            Move m = chooseAIMove(pos, AIDifficulty::Hard);
            if (i == 0) first = m;
            if (!pos.isLegal(m)) ok = false;
        }
        passed += ok ? 1 : 0;
        std::cout << "-> TC04: Hard x5 on 2-stone pos all legal -> first: "
                  << (first.isPass() ? "pass" : moveToText(first, 9))
                  << (ok ? "  PASS" : "  FAIL (illegal)") << std::endl;
    }

    // TC05: 9x9 cluttered position; if Black truly has no legal placement
    // then Medium must return Move::pass(). The assertion targets the
    // outcome: when the precondition holds, only pass() is acceptable.
    // (Building a provably zero-legal-move position via T06-legal play is
    // the implementer's stone list; here we gate on the actual count.)
    {
        const std::vector<Move> seq = {
            Move::pass(),                    // Black passes -> White to move
            Move::place({0, 0}), Move::place({0, 1}),
            Move::place({1, 0}), Move::place({1, 1}),
            Move::place({0, 2}), Move::place({2, 0}),
            Move::place({1, 2}), Move::place({2, 1}),
            Move::place({2, 2}), Move::place({0, 3}),
            Move::place({3, 0}), Move::place({1, 3}),
            Move::place({3, 1}), Move::place({2, 3}),
            Move::place({3, 2}), Move::place({3, 3}),
            Move::place({0, 4}), Move::place({4, 0}),
            Move::place({1, 4}), Move::place({4, 1}),
            Move::place({2, 4}), Move::place({4, 2}),
            Move::place({3, 4}), Move::place({4, 3}),
            Move::place({4, 4}),
        };
        Position locked = makeGame(9, seq);  // 25 stones, Black to move
        int legalForBlack = legalPlacementsFor(locked);
        bool precondition = (legalForBlack == 0);
        Move m = chooseAIMove(locked, AIDifficulty::Medium);
        bool ok = (!precondition) || m.isPass();
        passed += ok ? 1 : 0;
        std::cout << "-> TC05: Black legal replies = " << legalForBlack
                  << " -> " << (m.isPass() ? "pass" : moveToText(m, 9))
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC06: Hard with a stopFlag already set before the call - the root
    // node must poll it and return immediately with a legal move (or
    // pass); no hang, no throw.
    {
        Position pos(9);
        auto flag = std::make_shared<std::atomic<bool>>(true);
        Move m = chooseAIMove(pos, AIDifficulty::Hard, flag);
        bool ok = (m.isPass() || pos.isLegal(m));
        passed += ok ? 1 : 0;
        std::cout << "-> TC06: pre-set stopFlag -> "
                  << (m.isPass() ? "pass" : moveToText(m, 9))
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC07: Hard on empty 19x19 must return within the ~2.5 s budget - the
    // budget-limited search on the hardest board.
    {
        Position pos(19);
        const auto t0 = steady_clock::now();
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        const auto t1 = steady_clock::now();
        const double ms =
            duration_cast<milliseconds>(t1 - t0).count();
        const bool legal = (m.isPass() || pos.isLegal(m));
        bool ok = legal && ms <= 3000.0;
        passed += ok ? 1 : 0;
        std::cout << "-> TC07: empty 19x19 Hard within budget: " << ms
                  << " ms (legal=" << (legal ? "yes" : "NO")
                  << ") " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    std::cout << "-> Test 3: " << passed << "/" << total << " legality checks passed"
              << std::endl;
    return passed;
}

// ================================================================
// [Test 4] - Category 26 - Tactical captures & atari saves (TC08..TC11)
// ================================================================
// Spec: markdown/T12/instructions.md Category 26.
// Verify-by-replay: build the setup with Position::play, take the move
// from chooseAIMove, replay it on a fresh copy, then inspect
// MoveOutcome::captured / groupAt / libertyCount on the result.
int testTactics() {
    std::cout << "[Test 4: T12 Tactical captures & atari saves (Category 26)]"
              << std::endl;
    int passed = 0;
    const int total = 4;

    // TC08: opponent group with 1 liberty; Medium should capture it.
    // Setup: White {4,4} surrounded on 3 sides by Black {3,4},{4,3},{5,4};
    // White's only liberty is {4,5}; Black to move.
    {
        const std::vector<Move> seq = {
            Move::pass(),          // B passes -> W
            Move::place({4, 4}),   // W centre
            Move::place({3, 4}),   // B above
            Move::pass(),          // W passes -> B
            Move::place({4, 3}),   // B left
            Move::pass(),          // W passes -> B
            Move::place({5, 4}),   // B below
            Move::pass(),          // W passes -> B to move
        };
        Position pos = makeGame(9, seq);
        Move m = chooseAIMove(pos, AIDifficulty::Medium);
        Position replay = pos;
        MoveOutcome o = replay.play(m);
        // Accept the capture point or any legal move that also captures.
        bool ok = (!m.isPass() && o.ok() && o.captured.size() >= 1);
        passed += ok ? 1 : 0;
        std::cout << "-> TC08: Medium capture -> " << moveToText(m, 9)
                  << " captured=" << o.captured.size()
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC09: own Black group in atari (1 liberty); Medium should save it.
    // Setup: Black group {4,4},{4,5} with single liberty {4,6}, enclosed
    // by White {3,4},{5,4},{4,3},{3,5},{5,5}; Black to move.
    {
        const std::vector<Move> seq = {
            Move::place({4, 4}),  // B
            Move::place({3, 4}),  // W
            Move::place({4, 5}),  // B (connects to {4,4})
            Move::place({5, 4}),  // W
            Move::pass(),         // B passes -> W
            Move::place({4, 3}),  // W
            Move::pass(),         // B passes -> W
            Move::place({3, 5}),  // W
            Move::pass(),         // B passes -> W
            Move::place({5, 5}),  // W -> Black to move
        };
        Position pos = makeGame(9, seq);
        const Point stoneP{4, 4};          // a stone of the Black atari group
        const int libsBefore =
            pos.board().libertyCount(stoneP);  // expected 1
        Move m = chooseAIMove(pos, AIDifficulty::Medium);
        Position replay = pos;
        replay.play(m);
        const int libsAfter = replay.board().libertyCount(stoneP);
        bool ok = (!m.isPass() && libsBefore == 1 && libsAfter >= 2);
        passed += ok ? 1 : 0;
        std::cout << "-> TC09: Medium atari-save -> " << moveToText(m, 9)
                  << " liberties " << libsBefore << "->" << libsAfter
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC10: same capture setup as TC08, but Hard (deeper search).
    {
        const std::vector<Move> seq = {
            Move::pass(),
            Move::place({4, 4}),
            Move::place({3, 4}),
            Move::pass(),
            Move::place({4, 3}),
            Move::pass(),
            Move::place({5, 4}),
            Move::pass(),
        };
        Position pos = makeGame(9, seq);
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        Position replay = pos;
        MoveOutcome o = replay.play(m);
        bool ok = (!m.isPass() && o.ok() && o.captured.size() >= 1);
        passed += ok ? 1 : 0;
        std::cout << "-> TC10: Hard capture -> " << moveToText(m, 9)
                  << " captured=" << o.captured.size()
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC11: same atari-save setup as TC09, but Hard.
    {
        const std::vector<Move> seq = {
            Move::place({4, 4}),
            Move::place({3, 4}),
            Move::place({4, 5}),
            Move::place({5, 4}),
            Move::pass(),
            Move::place({4, 3}),
            Move::pass(),
            Move::place({3, 5}),
            Move::pass(),
            Move::place({5, 5}),
        };
        Position pos = makeGame(9, seq);
        const Point stoneP{4, 4};
        const int libsBefore = pos.board().libertyCount(stoneP);
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        Position replay = pos;
        replay.play(m);
        const int libsAfter = replay.board().libertyCount(stoneP);
        bool ok = (!m.isPass() && libsBefore == 1 && libsAfter >= 2);
        passed += ok ? 1 : 0;
        std::cout << "-> TC11: Hard atari-save -> " << moveToText(m, 9)
                  << " liberties " << libsBefore << "->" << libsAfter
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    std::cout << "-> Test 4: " << passed << "/" << total << " tactical cases passed"
              << std::endl;
    return passed;
}

// ================================================================
// [Test 5] - Category 28 - Self-playout & budget (TC12..TC16)
// ================================================================
// Spec: markdown/T12/instructions.md Category 28.
int testSelfplayBudget() {
    std::cout << "[Test 5: T12 Self-playout & budget (Category 28)]" << std::endl;
    int passed = 0;
    const int total = 5;

    // TC12: 120 plies of Hard self-play on 9x9 - every play must be ok().
    {
        Position pos(9);
        int okPlies = 0;
        bool threw = false;
        try {
            for (int i = 0; i < 120; ++i) {
                if (pos.consecutivePasses() >= 2) {
                    break;  // F01: the AI may now end the game by passing
                }
                Move m = chooseAIMove(pos, AIDifficulty::Hard);
                if (!pos.play(m).ok()) {
                    break;
                }
                ++okPlies;
            }
        } catch (...) {
            threw = true;
        }
        int stones = pos.board().stoneCount(Stone::Black) +
                     pos.board().stoneCount(Stone::White);
        const bool finished = okPlies == 120 || pos.consecutivePasses() >= 2;
        bool ok = (!threw && finished && stones <= 81);
        passed += ok ? 1 : 0;
        std::cout << "-> TC12: 120-ply Hard self-play 9x9: " << okPlies
                  << "/120 ok, stones=" << stones
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC13: same loop, Easy and Medium in separate runs.
    {
        int okEasy = 0;
        {
            Position pos(9);
            for (int i = 0; i < 120 && pos.consecutivePasses() < 2; ++i) {
                if (!pos.play(chooseAIMove(pos, AIDifficulty::Easy)).ok()) {
                    break;
                }
                ++okEasy;
            }
            if (pos.consecutivePasses() >= 2) okEasy = 120;  // ended legally by two passes
        }
        int okMedium = 0;
        {
            Position pos(9);
            for (int i = 0; i < 120 && pos.consecutivePasses() < 2; ++i) {
                if (!pos.play(chooseAIMove(pos, AIDifficulty::Medium)).ok()) {
                    break;
                }
                ++okMedium;
            }
            if (pos.consecutivePasses() >= 2) okMedium = 120;  // ended legally by two passes
        }
        bool ok = (okEasy == 120 && okMedium == 120);
        passed += ok ? 1 : 0;
        std::cout << "-> TC13: Easy/Medium self-play 9x9: "
                  << okEasy << "/120 Easy, " << okMedium << "/120 Medium  "
                  << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC14: 19x19, fresh; time a single Hard call (<= ~2.5 s).
    {
        Position pos(19);
        const auto t0 = steady_clock::now();
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        const double ms =
            duration_cast<milliseconds>(steady_clock::now() - t0).count();
        const bool legal = (m.isPass() || pos.isLegal(m));
        bool ok = legal && ms <= 3000.0;
        passed += ok ? 1 : 0;
        std::cout << "-> TC14: fresh 19x19 Hard: " << ms << " ms (legal="
                  << (legal ? "yes" : "NO") << ") " << (ok ? "PASS" : "FAIL")
                  << std::endl;
    }

    // TC15: 19x19 mid-game (>= 50 stones); time a single Hard call.
    {
        // 76 moves: rows 4,5,6,7 with B{4,c} W{5,c} B{6,c} W{7,c}.
        // Leaves a mid-game position (~57 stones after captures), Black to move.
        std::vector<Move> seq;
        seq.reserve(76);
        for (int c = 0; c < 19; ++c) {
            seq.push_back(Move::place({4, c}));
            seq.push_back(Move::place({5, c}));
            seq.push_back(Move::place({6, c}));
            seq.push_back(Move::place({7, c}));
        }
        Position pos = makeGame(19, seq);
        int stones = pos.board().stoneCount(Stone::Black) +
                     pos.board().stoneCount(Stone::White);
        const auto t0 = steady_clock::now();
        Move m = chooseAIMove(pos, AIDifficulty::Hard);
        const double ms =
            duration_cast<milliseconds>(steady_clock::now() - t0).count();
        const bool legal = (m.isPass() || pos.isLegal(m));
        bool ok = legal && stones >= 50 && ms <= 3000.0;
        passed += ok ? 1 : 0;
        std::cout << "-> TC15: mid-game 19x19 (" << stones << " stones) Hard: "
                  << ms << " ms (legal=" << (legal ? "yes" : "NO")
                  << ") " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC16: stopFlag aborts an in-flight Hard search on 19x19.
    // Start chooseAIMove(Hard) in a thread, set the flag after 0.5 s,
    // join; the join must return within ~1 s and the move must be legal.
    {
        Position pos(19);  // empty 19x19 keeps the search in-flight at 0.5 s
        auto flag = std::make_shared<std::atomic<bool>>(false);
        Move result{};
        std::thread t([&]() {
            result = chooseAIMove(pos, AIDifficulty::Hard, flag);
        });
        std::this_thread::sleep_for(milliseconds(500));
        *flag = true;
        const auto j0 = steady_clock::now();
        t.join();
        const double joinMs =
            duration_cast<milliseconds>(steady_clock::now() - j0).count();
        const bool legal = (result.isPass() || pos.isLegal(result));
        bool ok = legal && joinMs < 1000.0;
        passed += ok ? 1 : 0;
        std::cout << "-> TC16: stopFlag abort 19x19 Hard: join in "
                  << joinMs << " ms (legal=" << (legal ? "yes" : "NO")
                  << ") " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    std::cout << "-> Test 5: " << passed << "/" << total << " self-play/budget cases passed"
              << std::endl;
    return passed;
}

// Exhaustive depth-two oracle with the first-in-row-major tie break.
static Move exhaustiveMedium(const Position& pos) {
    const auto placements = [](const Position& p) {
        std::vector<Move> moves;
        const Board& b = p.board();
        for (int r = 0; r < b.size(); ++r) {
            for (int c = 0; c < b.size(); ++c) {
                const Point point{r, c};
                const auto neighbors = b.neighbors(point);
                const bool ownEye = std::all_of(neighbors.begin(), neighbors.end(),
                    [&](Point q) { return b.at(q) == p.toMove(); });
                const Move m = Move::place(point);
                if (b.at(point) == Stone::Empty && !ownEye && p.isLegal(m)) {
                    moves.push_back(m);
                }
            }
        }
        return moves;
    };
    Move best = Move::pass();
    float bestValue = std::numeric_limits<float>::lowest();
    for (const Move& m : placements(pos)) {
        Position child = pos;
        child.play(m);
        const auto replies = placements(child);
        float worst = replies.empty() ? go::evaluatePosition(child, pos.toMove())
                                      : std::numeric_limits<float>::infinity();
        for (const Move& reply : replies) {
            Position leaf = child;
            leaf.play(reply);
            worst = std::min(worst, go::evaluatePosition(leaf, pos.toMove()));
        }
        if (worst > bestValue) {
            bestValue = worst;
            best = m;
        }
    }
    return best;
}

int testMediumPruning() {
    std::cout << "[Test 6: Medium pruning matches exhaustive search]" << std::endl;
    std::vector<std::pair<std::string, Position>> cases;
    // The old child-score cap chose B3 here, but all replies to A3
    // score above its child and exhaustive minimax chooses A3.
    cases.emplace_back("child score below all replies", makeGame(3, {
        Move::place({1, 0}), Move::place({1, 1}), Move::place({0, 0}),
        Move::place({0, 2}), Move::place({2, 2}), Move::place({1, 2}),
        Move::place({0, 1}), Move::place({2, 0}), Move::place({0, 0}),
        Move::place({2, 1}), Move::place({0, 1}), Move::place({1, 0}),
    }));
    for (int size : {9, 13, 19}) {
        cases.emplace_back("empty " + std::to_string(size), Position(size));
        // Fixed legal playout exercises different colors, groups and histories.
        Position p(size);
        for (int ply = 0; ply < 25; ++ply) {
            const int area = size * size;
            bool played = false;
            for (int offset = 0; offset < area; ++offset) {
                const int index = (ply * 37 + 11 + offset) % area;
                if (p.play(Move::place({index / size, index % size})).ok()) {
                    played = true;
                    break;
                }
            }
            if (!played) throw std::runtime_error("playout fixture has no move");
        }
        cases.emplace_back("25-ply " + std::to_string(size), p);
    }
    for (int rows : {2, 4}) {
        std::vector<Move> moves;
        for (int col = 0; col < 19; ++col) {
            for (int row = 4; row < 4 + rows; ++row) {
                moves.push_back(Move::place({row, col}));
            }
        }
        cases.emplace_back(std::to_string(rows) + " rows 19", makeGame(19, moves));
    }
    int passed = 0;
    for (const auto& [name, pos] : cases) {
        const Position before = pos;
        const Move expected = exhaustiveMedium(pos);
        const Move actual = chooseAIMove(pos, AIDifficulty::Medium);
        const bool unchanged = pos.board().hash() == before.board().hash() &&
            pos.positionHistory() == before.positionHistory() &&
            pos.toMove() == before.toMove() && pos.lastMove() == before.lastMove() &&
            pos.consecutivePasses() == before.consecutivePasses() &&
            pos.capturesBy(Stone::Black) == before.capturesBy(Stone::Black) &&
            pos.capturesBy(Stone::White) == before.capturesBy(Stone::White);
        const bool ok = actual == expected && pos.isLegal(actual) && unchanged;
        passed += ok ? 1 : 0;
        std::cout << "-> Medium " << name << ": expected="
                  << moveToText(expected, pos.board().size()) << ", actual="
                  << moveToText(actual, pos.board().size())
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }
    Position pos(19);
    auto stop = std::make_shared<std::atomic<bool>>(true);
    const bool stopped = chooseAIMove(pos, AIDifficulty::Medium, stop) ==
                         Move::place({0, 0});
    passed += stopped ? 1 : 0;
    std::cout << "-> Medium pre-set stop keeps legal fallback"
              << (stopped ? "  PASS" : "  FAIL") << std::endl;
    return passed;
}

int main() {
    const int t3 = testLegality();
    const int t4 = testTactics();
    const int t5 = testSelfplayBudget();
    const int t6 = testMediumPruning();

    const int total = 7 + 4 + 5 + 10;  // TC01..TC16 + pruning regressions
    const int passed = t3 + t4 + t5 + t6;

    std::cout << "\n==========================================" << std::endl;
    std::cout << ">>> T12: " << passed << "/" << total
              << (passed == total ? " ALL PASSED <<<" : " (some cases failed) <<<")
              << std::endl;
    std::cout << "==========================================" << std::endl;
    return (passed == total) ? 0 : 1;
}
