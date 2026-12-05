// AI-assisted: see QAI22
//
// Build & run (from the repo root):
//   cmake -S . -B build -G Ninja
//   cmake --build build --target t11_tests
//   ./build/t11_tests

#include "Evaluator.h"
#include "Position.h"
#include "Board.h"
#include "Types.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>
#include <cassert>

using go::evaluatePosition;

// ===================== Category 24: T11 Heuristic Evaluator =====================
// Spec: markdown/T11/instructions.md §6. Board notation there is (col, row);
// Point{row, col}, so setups are flipped when played below.
// TC09/TC10 reference values are calibrated to 1e-6.
//
// Spec board -> legal Position (Black moves first; a pass by the leading
// color starts the sequence). Each case's expected value was verified by
// independent hand calculation of the weight sums (see T11_testing.md).
void testEvaluator() {
    std::cout << "[Test 2: T11 Evaluator (Category 24)]" << std::endl;
    int passed = 0;
    const int total = 11;

    // Independent reference: 0.5 * sum over empty cells of (own - opp
    // influence), each color's influence = sum of the weights of its two
    // smallest path distances (d: 0->1.0, 1->0.6, 2->0.4, 3->0.15,
    // 4->0.05, >=5->0). Mirrors the implementation's per-color top-2 BFS
    // with DISTINCT sources: every stone starts a wave at distance 0
    // tagged with its own index as source id, cells keep two
    // (distance, source) slots from two different sources, same-source
    // arrivals upgrade only their own slot, own-color stones are
    // traversable and opponent stones block; only pops with d < 4 relax.
    // Recomputed from the board, not from evaluatePosition.
    struct EvalEntry {
        int i;     // cell index
        int d;     // distance
        int src;   // source stone cell index
    };
    const auto referenceTerritory = [](const Board& b, Stone self) -> double {
        static const int kK = 4;
        const double w[5] = {1.0, 0.6, 0.4, 0.15, 0.05};
        const int s = b.size();
        const int n2 = s * s;
        auto inflSum = [&](Stone color) -> double {
            std::vector<int> d1(n2, -1), d2(n2, -1);
            std::vector<int> src1(n2, -1), src2(n2, -1);
            std::vector<EvalEntry> queue;
            queue.reserve(n2 * 2);
            for (int r = 0; r < s; ++r)
                for (int c = 0; c < s; ++c)
                    if (b.at({r, c}) == color) {
                        const int i = r * s + c;
                        d1[i] = 0;
                        src1[i] = i;
                        queue.push_back(EvalEntry{i, 0, i});
                    }
            const int kRowDelta[4] = {-1, 1, 0, 0};
            const int kColDelta[4] = {0, 0, -1, 1};
            for (std::size_t head = 0; head < queue.size(); ++head) {
                const int i = queue[head].i;
                const int d = queue[head].d;
                const int src = queue[head].src;
                const bool inSlot1 = (d1[i] == d && src1[i] == src);
                const bool inSlot2 = (d2[i] == d && src2[i] == src);
                if (!inSlot1 && !inSlot2) continue;  // stale pair
                if (d >= kK) continue;
                const int row = i / s;
                const int col = i % s;
                for (int dir = 0; dir < 4; ++dir) {
                    const int nr = row + kRowDelta[dir];
                    const int nc = col + kColDelta[dir];
                    if (nr < 0 || nr >= s || nc < 0 || nc >= s) continue;
                    const Stone cell = b.at({nr, nc});
                    if (cell != Stone::Empty && cell != color) continue;
                    const int ni = nr * s + nc;
                    const int nd = d + 1;
                    if (src1[ni] == src) {
                        // same source as slot 1: strict improvement only
                        if (nd < d1[ni]) {
                            d1[ni] = nd;
                            queue.push_back(EvalEntry{ni, nd, src});
                        }
                    } else if (src2[ni] == src) {
                        // same source as slot 2: strict improvement only
                        if (nd < d2[ni]) {
                            d2[ni] = nd;
                            queue.push_back(EvalEntry{ni, nd, src});
                        }
                    } else if (d1[ni] < 0 || nd <= d1[ni]) {
                        // new source at or ahead of slot 1: shift, then take
                        if (d1[ni] >= 0) {
                            d2[ni] = d1[ni];
                            src2[ni] = src1[ni];
                        }
                        d1[ni] = nd;
                        src1[ni] = src;
                        queue.push_back(EvalEntry{ni, nd, src});
                    } else if (d2[ni] < 0 || nd < d2[ni]) {
                        // new source fitting slot 2
                        d2[ni] = nd;
                        src2[ni] = src;
                        queue.push_back(EvalEntry{ni, nd, src});
                    }
                }
            }
            double sum = 0.0;
            for (int r = 0; r < s; ++r)
                for (int c = 0; c < s; ++c) {
                    if (b.at({r, c}) != Stone::Empty) continue;
                    const int i = r * s + c;
                    if (d1[i] >= 0) sum += w[d1[i]];
                    if (d2[i] >= 0) sum += w[d2[i]];
                }
            return sum;
        };
        return 0.5 * (inflSum(self) - inflSum(opponent(self)));
    };

    auto makeGame = [](int size, const std::vector<Move>& moves) {
        Position p(size);
        for (const Move& m : moves) {
            MoveOutcome o = p.play(m);
            assert(o.ok());
        }
        return p;
    };
    const Move P = Move::pass();  // used to hand the first move to White

    // TC01 — empty 9x9: both perspectives score exactly 0.
    {
        Position p(9);
        assert(evaluatePosition(p, Stone::Black) == 0.0f);
        assert(evaluatePosition(p, Stone::White) == 0.0f);
        std::cout << "  TC01 empty board == 0: OK" << std::endl;
        ++passed;
    }

    // TC02 — single Black stone: > 0 from Black's view, < 0 from White's.
    {
        Position p = makeGame(9, {Move::place({4, 4})});
        assert(evaluatePosition(p, Stone::Black) > 0.0f);
        assert(evaluatePosition(p, Stone::White) < 0.0f);
        std::cout << "  TC02 perspective sign: OK" << std::endl;
        ++passed;
    }

    // TC03 — no-atari antisymmetry: |e(Black) + e(White)| < 1e-6.
    {
        Position p = makeGame(9, {Move::place({4, 4}), Move::place({8, 0})});
        const double diff =
            std::abs(static_cast<double>(evaluatePosition(p, Stone::Black)) +
                     static_cast<double>(evaluatePosition(p, Stone::White)));
        assert(diff < 1e-6);
        std::cout << "  TC03 antisymmetry |eB+eW| = " << diff << " < 1e-6: OK" << std::endl;
        ++passed;
    }

    // TC04 — own group enters atari: e(A) - e(B) > 15.
    {
        Position a = makeGame(9, {Move::place({0, 0})});
        Position b = makeGame(9, {Move::place({0, 0}), Move::place({0, 1})});
        const float eA = evaluatePosition(a, Stone::Black);
        const float eB = evaluatePosition(b, Stone::Black);
        assert(eA - eB > 15.0f);
        std::cout << "  TC04 own atari drop = " << (eA - eB) << " > 15: OK" << std::endl;
        ++passed;
    }

    // TC05 — opponent group in atari: e(B) - e(A) > 10.
    {
        Position a = makeGame(9, {P, Move::place({0, 0})});          // A: White(0,0)
        Position b = makeGame(9, {P, Move::place({0, 0}), Move::place({0, 1})});  // + Black(0,1)
        const float eA = evaluatePosition(a, Stone::Black);
        const float eB = evaluatePosition(b, Stone::Black);
        assert(eB - eA > 10.0f);
        std::cout << "  TC05 opp atari gain = " << (eB - eA) << " > 10: OK" << std::endl;
        ++passed;
    }

    // TC06 — center stone scores more territory than corner stone.
    {
        Position corner = makeGame(9, {Move::place({0, 0})});
        Position center = makeGame(9, {Move::place({4, 4})});
        const float eCorner = evaluatePosition(corner, Stone::Black);
        const float eCenter = evaluatePosition(center, Stone::Black);
        assert(eCenter > eCorner);
        std::cout << "  TC06 territory proximity " << eCenter << " > " << eCorner << ": OK" << std::endl;
        ++passed;
    }

    // TC07 — determinism: two consecutive calls return bit-identical floats.
    {
        Position p = makeGame(9, {Move::place({3, 2}), Move::place({4, 5})});
        const float b1 = evaluatePosition(p, Stone::Black);
        const float b2 = evaluatePosition(p, Stone::Black);
        const float w1 = evaluatePosition(p, Stone::White);
        const float w2 = evaluatePosition(p, Stone::White);
        assert(std::memcmp(&b1, &b2, sizeof(float)) == 0);
        assert(std::memcmp(&w1, &w2, sizeof(float)) == 0);
        std::cout << "  TC07 determinism bitwise-equal: OK" << std::endl;
        ++passed;
    }

    // TC08 — read-only: board state and toMove() unchanged by evaluation.
    {
        Position p = makeGame(9, {Move::place({1, 1})});
        const int bBefore = p.board().stoneCount(Stone::Black);
        const int wBefore = p.board().stoneCount(Stone::White);
        const Stone turnBefore = p.toMove();
        evaluatePosition(p, Stone::Black);
        assert(p.board().stoneCount(Stone::Black) == bBefore);
        assert(p.board().stoneCount(Stone::White) == wBefore);
        assert(p.toMove() == turnBefore);
        std::cout << "  TC08 read-only invariants: OK" << std::endl;
        ++passed;
    }

    // TC09 — calibration, 19x19 center stone: eval == 5.1 (1 + 4.1).
    // territory = 0.5 * (4*d1 + 8*d2 + 12*d3 + 16*d4) with weights
    // {1.0, 0.6, 0.4, 0.15, 0.05} = 4.1.
    {
        Position p = makeGame(19, {Move::place({8, 8})});
        const float e = evaluatePosition(p, Stone::Black);
        assert(std::abs(e - 5.1f) < 1e-6);
        std::cout << "  TC09 19x19 center = " << e << " (ref 5.1): OK" << std::endl;
        ++passed;
    }

    // TC10 — calibration, 9x9 corner stone: eval == 2.625 (1 + 1.625).
    // territory = 0.5 * (2*d1 + 3*d2 + 4*d3 + 5*d4) with weights
    // {1.0, 0.6, 0.4, 0.15, 0.05} = 1.625.
    {
        Position p = makeGame(9, {Move::place({0, 0})});
        const float e = evaluatePosition(p, Stone::Black);
        assert(std::abs(e - 2.625f) < 1e-6);
        std::cout << "  TC10 9x9 corner = " << e << " (ref 2.625): OK" << std::endl;
        ++passed;
    }

    // TC11 — atari requires exactly 1 liberty (a black group of 2 stones).
    // Spec (col,row). Board A: Black (1,1),(1,2); White (0,1),(0,2),(2,2),(2,1)
    // -> black group liberties (1,0),(1,3): 2 liberties, NOT atari.
    //    e(A) = material (2 - 4 = -2.0; spec §6 "1.0" is the per-stone value,
    //    not a stone count) + territory, no atari term.
    // Board B = A + White (1,0): black group squeezed to 1 liberty (1,3) -> own atari,
    //    e(B) adds own-atari (-15) plus a small territory reshuffle, so gap > 15.
    {
        // Legal line. Spec coordinates; Point{row, col} = (col -> col, row -> row),
        // i.e. Point{row=r, col=c} plays spec cell (col=c, row=r). Black moves
        // first and a Black pass hands each White turn, so the 4 White stones need
        // interleaved Black passes (and the closing White stone does too).
        const std::vector<Move> aMoves = {
            Move::place({1, 1}),  // B at (col,row) (1,1)
            Move::place({1, 0}),  // W at (col,row) (0,1)
            Move::place({2, 1}),  // B at (col,row) (1,2)
            Move::place({2, 0}),  // W at (col,row) (0,2)
            P,                    // B pass
            Move::place({2, 2}),  // W at (col,row) (2,2)
            P,                    // B pass
            Move::place({1, 2}),  // W at (col,row) (2,1)
        };
        // Board B: after A's 8 moves it is Black's turn, so Black passes and
        // White plays the closing stone at spec (col,row) (1,0) = Point{0,1},
        // the one liberty that drops the black group to a single liberty.
        std::vector<Move> bMoves = aMoves;
        bMoves.push_back(P);                  // B pass (hands the turn to White)
        bMoves.push_back(Move::place({0, 1}));  // W at (col,row) (1,0): closes the liberty
        const Position a = makeGame(9, aMoves);
        const Position b = makeGame(9, bMoves);

        const float eA = evaluatePosition(a, Stone::Black);
        const float eB = evaluatePosition(b, Stone::Black);
        assert(eA - eB > 15.0f);

        // A has no atari: e(A) must equal material (-2.0) plus the
        // independently recomputed territory of the same board.
        const double refA = -2.0 + referenceTerritory(a.board(), Stone::Black);
        assert(std::abs(static_cast<double>(eA) - refA) < 1e-6);

        // B has exactly one own group in atari: e(B) must equal material
        // (-3.0) + one own-atari penalty (-15.0) + territory. Pinning the
        // score to a SINGLE -15.0 penalty is what catches group
        // double-counting (a per-stone count would add a second -15.0 and
        // miss this by 15.0, which the > 15 gap check above would not).
        const double refB = -3.0 - 15.0 + referenceTerritory(b.board(), Stone::Black);
        assert(std::abs(static_cast<double>(eB) - refB) < 1e-6);
        std::cout << "  TC11 atari gap = " << (eA - eB) << " > 15, and e(A) = "
                  << eA << " matches -2.0 + reference territory: OK" << std::endl;
        ++passed;
    }

    std::cout << "-> Test 2: " << passed << "/" << total << " evaluator cases passed!" << std::endl;
}

int main() {
    testEvaluator();
    std::cout << "\n==========================================" << std::endl;
    std::cout << ">>> T11 Verification: 11/11 tests PASSED <<<" << std::endl;
    std::cout << "==========================================" << std::endl;
    return 0;
}
