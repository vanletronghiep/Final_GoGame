// AI-assisted: see QAI26
// ---------------------------------------------------------------
// T13 - Asynchronous AIPlayer (request / poll / cancel)
// Automated test suite (TC01..TC12)
//
// Build & run (from the repository root):
//
//   cmake -S . -B build -G Ninja
//   cmake --build build --target t13_tests
//   ./build/t13_tests
//
// (Never run a plain `cmake --build build` with no --target before T22
// lands — it fails at the GoGame link step; always build a single target.)
//
// The suite is fully headless: it exercises only the gocore API
// (AI.h / Position.h / Board.h / Types.h) and never touches SFML.
//
// [Test 1] Idle, dispatch & consume semantics         TC01..TC04
// [Test 2] Pass fallback & legality across tiers      TC05..TC06
// [Test 3] Cancel & lifecycle contracts               TC07..TC11
// [Test 4] Repeated cycles (state hygiene)            TC12
// ---------------------------------------------------------------
//
// Coordinate convention: Point{row, col}, 0-indexed top-down, row = size -
// rowNumber. The setups below build Point{row, col} objects directly from
// the code grid (same idiom as tests/t12_tests.cpp).
//
// "Drive to completion" (instructions.md §5-6): poll takeDecision() every
// 10 ms up to a bounded timeout. A timeout is an unconditional failure —
// a search must never run away. All flag/timing assertions use Hard on
// 19x19: it is the tier whose search is both long and flag-observed
// (Easy/Medium never see the stop flag and finish instantly).
//
// ------------------------------------------------------------------
// Helpers.
// ------------------------------------------------------------------
#include "AI.h"
#include "Board.h"
#include "Position.h"
#include "Types.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono;
// NB: do NOT "using namespace std::chrono::literals" — duration literals
// below are spelled out explicitly.

// Replay a fixed move list on an empty board, asserting every move is
// accepted (same idiom as tests/t12_tests.cpp).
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

// 19x19 midgame: the T12 TC15 76-move replay — rows 4,5,6,7, columns
// 0..18, column by column B{4,c} W{5,c} B{6,c} W{7,c}. Leaves a
// midgame position (~57 stones after captures), Black to move.
static Position midgame19() {
    std::vector<Move> seq;
    seq.reserve(76);
    for (int c = 0; c < 19; ++c) {
        seq.push_back(Move::place({4, c}));
        seq.push_back(Move::place({5, c}));
        seq.push_back(Move::place({6, c}));
        seq.push_back(Move::place({7, c}));
    }
    return makeGame(19, seq);
}

// 9x9 setup with several stones: rows 4,5, columns 0..8,
// column by column B{4,c} W{5,c} -> 18 stones, Black to move.
static Position small9() {
    std::vector<Move> seq;
    seq.reserve(18);
    for (int c = 0; c < 9; ++c) {
        seq.push_back(Move::place({4, c}));
        seq.push_back(Move::place({5, c}));
    }
    return makeGame(9, seq);
}

// 19x19 position deliberately different from midgame19(): rows 4,5 only
// -> 38 stones, Black to move. Used as the "newer" position in TC09.
static Position other19() {
    std::vector<Move> seq;
    seq.reserve(38);
    for (int c = 0; c < 19; ++c) {
        seq.push_back(Move::place({4, c}));
        seq.push_back(Move::place({5, c}));
    }
    return makeGame(19, seq);
}

// Drive a requested search to completion by polling takeDecision() every
// 10 ms. Returns the delivered move; std::nullopt means the timeout
// expired (unconditional failure per instructions.md §6).
static std::optional<Move> driveToCompletion(AIPlayer& ai, long long timeoutMs) {
    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    for (;;) {
        std::optional<Move> m = ai.takeDecision();
        if (m.has_value()) return m;
        if (steady_clock::now() >= deadline) return std::nullopt;
        std::this_thread::sleep_for(milliseconds(10));
    }
}

// ================================================================
// [Test 1] Idle, dispatch & consume semantics (TC01..TC04)
// ================================================================
int testIdleDispatch() {
    std::cout << "[Test 1: AIPlayer idle / dispatch / consume (TC01..TC04)]"
              << std::endl;
    int passed = 0;
    const int total = 4;

    // TC01: initial idle state — fresh player never thinks, never
    // delivers, and cancel() is a harmless no-op.
    {
        AIPlayer ai;
        bool thinking = ai.isThinking();
        bool took = ai.takeDecision().has_value();
        ai.cancel();
        bool stillIdle = !ai.isThinking();
        bool stillNothing = !ai.takeDecision().has_value();
        bool ok = !thinking && !took && stillIdle && stillNothing;
        passed += ok ? 1 : 0;
        std::cout << "-> TC01: fresh player idle: thinking=" << thinking
                  << ", takeDecision=" << (took ? "move" : "nullopt")
                  << "; after cancel(): thinking=" << ai.isThinking()
                  << ", takeDecision=" << (stillNothing ? "nullopt" : "move")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC02: Hard on a 19x19 midgame flags "thinking" immediately after
    // dispatch; driving to completion yields one legal move; the player
    // is idle afterwards.
    {
        Position pos = midgame19();
        int stones = pos.board().stoneCount(Stone::Black) +
                     pos.board().stoneCount(Stone::White);
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        bool thinking = ai.isThinking();
        const auto t0 = steady_clock::now();
        std::optional<Move> r = driveToCompletion(ai, 10000);
        double driveMs =
            duration_cast<microseconds>(steady_clock::now() - t0).count() / 1000.0;
        bool legal = r && (r->isPass() || pos.isLegal(*r));
        bool idle = !ai.isThinking();
        bool ok = thinking && legal && idle;
        passed += ok ? 1 : 0;
        std::cout << "-> TC02: Hard 19x19 midgame (" << stones
                  << " stones, Black to move): thinking=" << thinking
                  << " -> " << (r ? (r->isPass() ? "pass" : moveToText(*r, 19))
                                  : "NO MOVE (timeout)")
                  << " in " << driveMs << " ms, legal=" << (legal ? "yes" : "NO")
                  << ", idle after=" << idle << (ok ? "  PASS" : "  FAIL")
                  << std::endl;
    }

    // TC03: takeDecision() is a zero-wait poll — three back-to-back
    // calls while a Hard search is in flight must each return nullopt
    // promptly (microseconds), and a later poll yields the move.
    {
        Position pos = midgame19();
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        const auto t0 = steady_clock::now();
        long long worstUs = 0;
        bool allNullopt = true;
        for (int i = 0; i < 3; ++i) {
            const auto p0 = steady_clock::now();
            bool got = ai.takeDecision().has_value();
            long long us =
                duration_cast<microseconds>(steady_clock::now() - p0).count();
            worstUs = std::max(worstUs, us);
            if (got) allNullopt = false;
        }
        double pollsElapsedMs =
            duration_cast<microseconds>(steady_clock::now() - t0).count() / 1000.0;
        std::optional<Move> r = driveToCompletion(ai, 10000);
        bool legal = r && (r->isPass() || pos.isLegal(*r));
        bool idle = !ai.isThinking();
        bool ok = allNullopt && worstUs < 5000 && legal && idle;
        passed += ok ? 1 : 0;
        std::cout << "-> TC03: 3 back-to-back polls while Hard in flight: "
                  << (allNullopt ? "all nullopt" : "DELIVERED EARLY")
                  << ", worst poll=" << worstUs << " us (poll loop elapsed "
                  << pollsElapsedMs
                  << " ms; a blocking poll would have waited ~2.2 s), then "
                  << (r ? (r->isPass() ? "pass" : moveToText(*r, 19)) : "NO MOVE")
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC04: a decision is consumed exactly once — after driving to
    // completion, later takeDecision() calls (even after short sleeps
    // in case the search lingers) always return nullopt.
    {
        Position pos = midgame19();
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        std::optional<Move> first = driveToCompletion(ai, 10000);
        std::this_thread::sleep_for(milliseconds(30));
        bool again1 = ai.takeDecision().has_value();
        std::this_thread::sleep_for(milliseconds(30));
        bool again2 = ai.takeDecision().has_value();
        bool legal = first && (first->isPass() || pos.isLegal(*first));
        bool idle = !ai.isThinking();
        bool ok = legal && !again1 && !again2 && idle;
        passed += ok ? 1 : 0;
        std::cout << "-> TC04: consumed once: first="
                  << (first ? (first->isPass() ? "pass" : moveToText(*first, 19))
                            : "NO MOVE")
                  << (legal ? " (legal)" : " (UNEXPECTED)")
                  << ", re-polls=" << (again1 || again2 ? "REDELIVERED" : "nullopt")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    std::cout << "-> Test 1: " << passed << "/" << total
              << " idle/dispatch/consume cases passed" << std::endl;
    return passed;
}

// ================================================================
// [Test 2] Pass fallback & legality across tiers (TC05..TC06)
// ================================================================
int testContract() {
    std::cout << "[Test 2: pass fallback & legality across tiers (TC05..TC06)]"
              << std::endl;
    int passed = 0;
    const int total = 2;

    // TC05: zero legal placements -> only pass() is acceptable.
    // (A provably fully-locked board is unreachable via legal play;
    // as in T12 TC05 we reuse the 25-stone locked setup and gate on
    // the actual legal-placement count computed here.)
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
        const bool precondition = (legalForBlack == 0);
        AIPlayer ai;
        ai.requestMove(locked, AIDifficulty::Easy);
        std::optional<Move> r = driveToCompletion(ai, 5000);
        bool legalMove = r && (r->isPass() || locked.isLegal(*r));
        bool passWhenLocked = !precondition || (r && r->isPass());
        bool idle = !ai.isThinking();
        bool ok = r && legalMove && passWhenLocked && idle;
        passed += ok ? 1 : 0;
        std::cout << "-> TC05: locked 9x9, Black legal replies = "
                  << legalForBlack << " -> "
                  << (r ? (r->isPass() ? "pass" : moveToText(*r, 9)) : "NO MOVE")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC06: legality across difficulties on one 9x9 setup with several
    // stones. Easy is repeated 5 times — legality only, never a
    // specific move (Easy is rng-driven); Medium and Hard once each.
    {
        Position pos = small9();
        int stones = pos.board().stoneCount(Stone::Black) +
                     pos.board().stoneCount(Stone::White);
        bool ok = true;
        bool haveFirst = false;
        Move firstEasy{};
        for (int rep = 0; rep < 5; ++rep) {
            AIPlayer ai;
            ai.requestMove(pos, AIDifficulty::Easy);
            std::optional<Move> r = driveToCompletion(ai, 5000);
            if (!r || !(r->isPass() || pos.isLegal(*r)) ||
                ai.isThinking()) {
                ok = false;
            }
            if (rep == 0 && r.has_value()) {
                firstEasy = *r;
                haveFirst = true;
            }
        }
        for (AIDifficulty d : {AIDifficulty::Medium, AIDifficulty::Hard}) {
            AIPlayer ai;
            ai.requestMove(pos, d);
            std::optional<Move> r = driveToCompletion(ai, 10000);
            if (!r || !(r->isPass() || pos.isLegal(*r)) ||
                ai.isThinking()) {
                ok = false;
            }
        }
        passed += ok ? 1 : 0;
        std::cout << "-> TC06: " << stones << "-stone 9x9, Easy x5 + Medium + "
                  << "Hard: " << (ok ? "all legal" : "ILLEGAL OR STUCK")
                  << (haveFirst ? ", first Easy: " +
                       (firstEasy.isPass() ? "pass" : moveToText(firstEasy, 9))
                                : "")
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    std::cout << "-> Test 2: " << passed << "/" << total
              << " pass/legality cases passed" << std::endl;
    return passed;
}

// ================================================================
// [Test 3] Cancel & lifecycle contracts (TC07..TC11)
// ================================================================
int testCancelLifecycle() {
    std::cout << "[Test 3: cancel & lifecycle (TC07..TC11)]" << std::endl;
    int passed = 0;
    const int total = 5;

    // TC07: cancel() on an in-flight Hard 19x19 search returns well
    // under the 50 ms acceptance budget; afterwards the player is idle
    // and the cancelled result is never delivered.
    {
        Position pos = midgame19();
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        std::this_thread::sleep_for(milliseconds(150));  // worker in flight
        const auto t0 = steady_clock::now();
        ai.cancel();
        double cancelMs =
            duration_cast<microseconds>(steady_clock::now() - t0).count() / 1000.0;
        bool thinking = ai.isThinking();
        bool early = ai.takeDecision().has_value();
        bool ok = cancelMs < 50.0 && !thinking && !early;
        passed += ok ? 1 : 0;
        std::cout << "-> TC07: cancel in-flight Hard 19x19: " << cancelMs
                  << " ms (< 50 ms), thinking=" << thinking
                  << ", immediate takeDecision=" << (early ? "move" : "nullopt")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC08: after a cancel, a 5 s poll window never delivers the
    // cancelled result, and the same player then completes a fresh
    // Hard search normally (no leaked state, nothing wedged).
    {
        Position pos = midgame19();
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        std::this_thread::sleep_for(milliseconds(150));
        ai.cancel();
        int deliveries = 0;
        const auto winEnd = steady_clock::now() + milliseconds(5000);
        while (steady_clock::now() < winEnd) {
            if (ai.takeDecision().has_value()) ++deliveries;
            std::this_thread::sleep_for(milliseconds(50));
        }
        ai.requestMove(pos, AIDifficulty::Hard);
        bool thinking = ai.isThinking();
        const auto t0 = steady_clock::now();
        std::optional<Move> r = driveToCompletion(ai, 10000);
        double driveMs =
            duration_cast<microseconds>(steady_clock::now() - t0).count() / 1000.0;
        bool legal = r && (r->isPass() || pos.isLegal(*r));
        bool idle = !ai.isThinking();
        bool ok = deliveries == 0 && thinking && legal && idle;
        passed += ok ? 1 : 0;
        std::cout << "-> TC08: 5 s window after cancel: deliveries="
                  << deliveries << "; fresh Hard drive -> "
                  << (r ? (r->isPass() ? "pass" : moveToText(*r, 19))
                        : "NO MOVE")
                  << " in " << driveMs << " ms (legal=" << (legal ? "yes" : "NO")
                  << "), idle after=" << idle
                  << (ok ? "  PASS" : "  FAIL") << std::endl;
    }

    // TC09: requestMove replaces an in-flight operation — exactly one
    // move is ever delivered, and it must be legal for the NEWER
    // position's toMove (the superseded search's result is dropped).
    {
        Position posOld = midgame19();
        Position posNew = other19();
        bool thinkingAtReplace = false;
        bool idleAfter = false;
        int extra = 0;
        std::optional<Move> delivered;
        {
            AIPlayer ai;
            ai.requestMove(posOld, AIDifficulty::Hard);
            std::this_thread::sleep_for(milliseconds(150));  // in flight
            ai.requestMove(posNew, AIDifficulty::Medium);    // supersede
            thinkingAtReplace = ai.isThinking();
            // Medium at 19x19 scans every legal reply for every candidate
            // (~323 candidates x ~323 replies at this setup ~= 10 s); the
            // budget must comfortably exceed that — 20 s (timeout here is
            // still an unconditional failure, it is only a safety net).
            delivered = driveToCompletion(ai, 20000);
            idleAfter = !ai.isThinking();
            if (ai.takeDecision().has_value()) ++extra;
            if (ai.takeDecision().has_value()) ++extra;
        }
        bool legalNew =
            delivered && (delivered->isPass() || posNew.isLegal(*delivered));
        bool legalOld =
            delivered && (delivered->isPass() || posOld.isLegal(*delivered));
        bool ok = delivered && legalNew && thinkingAtReplace && idleAfter &&
                  extra == 0;
        passed += ok ? 1 : 0;
        std::cout << "-> TC09: Hard in flight, superseded by Medium on a "
                  << "different 19x19 position: delivered="
                  << (delivered
                          ? (delivered->isPass() ? "pass"
                                                 : moveToText(*delivered, 19))
                          : "NO MOVE")
                  << " (legal for new: " << (legalNew ? "yes" : "NO")
                  << "; legal for old: " << (legalOld ? "yes" : "no")
                  << "), extra deliveries=" << extra
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC10: repeated cancels are safe — twice while in flight, twice
    // while idle — no crash, no hang; the same object then completes
    // an Easy round trip.
    {
        Position pos = midgame19();
        Position easy9 = small9();
        AIPlayer ai;
        ai.requestMove(pos, AIDifficulty::Hard);
        std::this_thread::sleep_for(milliseconds(150));  // in flight
        const auto c1 = steady_clock::now();
        ai.cancel();
        double ms1 =
            duration_cast<microseconds>(steady_clock::now() - c1).count() / 1000.0;
        const auto c2 = steady_clock::now();
        ai.cancel();
        double ms2 =
            duration_cast<microseconds>(steady_clock::now() - c2).count() / 1000.0;
        bool mid = !ai.isThinking();
        ai.cancel();
        ai.cancel();
        bool idleAfter = !ai.isThinking();
        ai.requestMove(easy9, AIDifficulty::Easy);
        std::optional<Move> r = driveToCompletion(ai, 5000);
        bool ok = ms1 < 50.0 && ms2 < 50.0 && mid && idleAfter && r &&
                  (r->isPass() || easy9.isLegal(*r)) && !ai.isThinking();
        passed += ok ? 1 : 0;
        std::cout << "-> TC10: cancel x2 in flight (" << ms1 << " ms / "
                  << ms2 << " ms) + x2 idle, then Easy round trip -> "
                  << (r ? (r->isPass() ? "pass" : moveToText(*r, 9)) : "NO MOVE")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    // TC11: destructor with an in-flight search — scope exit must not
    // block on the worker (< ~100 ms), and a fresh player then works.
    {
        Position pos = midgame19();
        Position easy9 = small9();
        bool wasThinking = false;
        double exitMs = 0.0;
        {
            steady_clock::time_point t0;
            {
                AIPlayer ai;
                ai.requestMove(pos, AIDifficulty::Hard);
                std::this_thread::sleep_for(milliseconds(150));  // in flight
                wasThinking = ai.isThinking();                   // at exit
                t0 = steady_clock::now();  // t0 = last act: measure ONLY the exit
            }                                     // ~AIPlayer() runs here
            exitMs =
                duration_cast<microseconds>(steady_clock::now() - t0).count() /
                1000.0;
        }
        AIPlayer ai;
        ai.requestMove(easy9, AIDifficulty::Easy);
        std::optional<Move> r = driveToCompletion(ai, 5000);
        bool legal = r && (r->isPass() || easy9.isLegal(*r)) &&
                     !ai.isThinking();
        bool ok = exitMs < 100.0 && wasThinking && legal;
        passed += ok ? 1 : 0;
        std::cout << "-> TC11: scope exit with in-flight Hard: " << exitMs
                  << " ms (< 100 ms; destructor never joins), thinking at "
                  << "exit=" << wasThinking << ", fresh player round trip -> "
                  << (r ? (r->isPass() ? "pass" : moveToText(*r, 9)) : "NO MOVE")
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    std::cout << "-> Test 3: " << passed << "/" << total
              << " cancel/lifecycle cases passed" << std::endl;
    return passed;
}

// ================================================================
// [Test 4] Repeated cycles — state hygiene (TC12)
// ================================================================
int testCycles() {
    std::cout << "[Test 4: repeated cycles / state hygiene (TC12)]" << std::endl;
    int passed = 0;
    const int total = 1;

    // TC12: three successive Medium (9x9) cycles on one player: right
    // after each dispatch isThinking() is true, the delivered move is
    // legal for the position, and the player is idle again — no drift
    // between cycles.
    {
        Position pos = small9();
        AIPlayer ai;
        bool ok = true;
        std::string moves;
        for (int cycle = 1; cycle <= 3; ++cycle) {
            ai.requestMove(pos, AIDifficulty::Medium);
            bool thinking = ai.isThinking();
            std::optional<Move> r = driveToCompletion(ai, 5000);
            bool legal = r && (r->isPass() || pos.isLegal(*r));
            bool idle = !ai.isThinking();
            if (!thinking || !legal || !idle) ok = false;
            moves += (cycle > 1 ? ", " : "") +
                     (r ? (r->isPass() ? "pass" : moveToText(*r, 9)) : "NO MOVE");
        }
        passed += ok ? 1 : 0;
        std::cout << "-> TC12: 3 successive Medium 9x9 cycles: " << moves
                  << " " << (ok ? "PASS" : "FAIL") << std::endl;
    }

    std::cout << "-> Test 4: " << passed << "/" << total
              << " state-hygiene case passed" << std::endl;
    return passed;
}

int main() {
    const int t1 = testIdleDispatch();
    const int t2 = testContract();
    const int t3 = testCancelLifecycle();
    const int t4 = testCycles();

    const int total = 4 + 2 + 5 + 1;  // TC01..TC12
    const int passed = t1 + t2 + t3 + t4;

    std::cout << "\n==========================================" << std::endl;
    std::cout << ">>> T13: " << passed << "/" << total
              << (passed == total ? " ALL PASSED <<<" : " (some cases failed) <<<")
              << std::endl;
    std::cout << "==========================================" << std::endl;
    return (passed == total) ? 0 : 1;
}
