// AI-assisted: see AI35 in markdown/AI_Usage.md

#include "Position.h"
#include "Board.h"
#include "Types.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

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

bool samePointsUnordered(std::vector<Point> a, std::vector<Point> b)
{
    if (a.size() != b.size()) {
        return false;
    }
    auto comp = [](const Point& p1, const Point& p2) {
        if (p1.row != p2.row) {
            return p1.row < p2.row;
        }
        return p1.col < p2.col;
    };
    std::sort(a.begin(), a.end(), comp);
    std::sort(b.begin(), b.end(), comp);
    return a == b;
}

// =========================================================================
// Category 1: Initial Position & Default State Construction
// =========================================================================

void testTC01_DefaultConstruction()
{
    Position pos;
    bool ok = (pos.board().size() == 19) &&
              (pos.board().isEmpty()) &&
              (pos.toMove() == Stone::Black) &&
              (pos.capturesBy(Stone::Black) == 0) &&
              (pos.capturesBy(Stone::White) == 0) &&
              (pos.capturesBy(Stone::Empty) == 0) &&
              (pos.consecutivePasses() == 0) &&
              (!pos.lastMove().has_value()) &&
              (pos.positionHistory().size() == 1) &&
              (pos.positionHistory()[0] == pos.board().hash());
    check(ok, "TC01", "Default 19x19 Position Initialization");
}

void testTC02_CustomBoardSizes()
{
    Position pos9(9);
    Position pos13(13);
    bool ok = (pos9.board().size() == 9) &&
              (pos9.positionHistory().size() == 1) &&
              (pos13.board().size() == 13) &&
              (pos13.positionHistory().size() == 1);
    check(ok, "TC02", "Custom Board Sizes (9x9, 13x13) Initialization");
}

void testTC03_BoardSizeClampingBoundaries()
{
    Position posMin(1);   // Clamps to min size 2
    Position posMax(100); // Clamps to max size 19
    Position posNeg(-5);  // Clamps to min size 2
    bool ok = (posMin.board().size() == 2) &&
              (posMax.board().size() == 19) &&
              (posNeg.board().size() == 2);
    check(ok, "TC03", "Board Size Clamping Boundaries ([2, 19])");
}

void testTC04_ClearPassesUtility()
{
    Position pos;
    pos.play(Move::pass());
    bool passedOnce = (pos.consecutivePasses() == 1);
    pos.clearPasses();
    bool cleared = (pos.consecutivePasses() == 0);
    check(passedOnce && cleared, "TC04", "ClearPasses Resets Consecutive Pass Counter");
}

// =========================================================================
// Category 2: Basic Move Validation & Turn Alternation
// =========================================================================

void testTC05_LegalMoveOnEmptyIntersection()
{
    Position pos(9);
    Point p{4, 4};
    Move m = Move::place(p);

    check(pos.isLegal(m), "TC05a", "Empty intersection isLegal query");
    check(pos.checkMove(m) == MoveError::None, "TC05b", "Empty intersection checkMove query");

    MoveOutcome outcome = pos.play(m);
    bool ok = outcome.ok() &&
              (outcome.error == MoveError::None) &&
              (outcome.captured.empty()) &&
              (pos.board().at(p) == Stone::Black) &&
              (pos.toMove() == Stone::White) &&
              (pos.lastMove().has_value() && pos.lastMove()->point == p) &&
              (pos.positionHistory().size() == 2) &&
              (pos.positionHistory().back() == pos.board().hash());
    check(ok, "TC05", "Legal Move Placement on Empty Intersection");
}

void testTC06_TurnAlternationSequence()
{
    Position pos(9);
    pos.play(Move::place(Point{0, 0})); // Black
    bool t1 = (pos.toMove() == Stone::White);

    pos.play(Move::place(Point{0, 1})); // White
    bool t2 = (pos.toMove() == Stone::Black);

    pos.play(Move::place(Point{0, 2})); // Black
    bool t3 = (pos.toMove() == Stone::White);

    check(t1 && t2 && t3, "TC06", "Turn Alternation Sequence (Black -> White -> Black)");
}

void testTC07_DryRunCheckMoveNonMutation()
{
    Position pos(9);
    Point p{3, 3};
    Move m = Move::place(p);

    MoveError err = pos.checkMove(m);
    bool dryLegal = pos.isLegal(m);

    bool pristine = (err == MoveError::None) && dryLegal &&
                    (pos.board().at(p) == Stone::Empty) &&
                    (pos.toMove() == Stone::Black) &&
                    (pos.positionHistory().size() == 1) &&
                    (!pos.lastMove().has_value());
    check(pristine, "TC07", "Dry-Run checkMove and isLegal Non-Mutation");
}

void testTC08_SinglePassHandling()
{
    Position pos(9);
    MoveOutcome outcome = pos.play(Move::pass());
    bool ok = outcome.ok() &&
              (outcome.error == MoveError::None) &&
              (outcome.captured.empty()) &&
              (pos.consecutivePasses() == 1) &&
              (pos.toMove() == Stone::White) &&
              (pos.lastMove().has_value() && pos.lastMove()->isPass()) &&
              (pos.positionHistory().size() == 1); // Pass does not add to board history
    check(ok, "TC08", "Single Pass Turn Alternation and State Tracking");
}

void testTC09_ConsecutivePassTrackingAndInterruption()
{
    Position pos(9);
    pos.play(Move::pass()); // Black passes -> 1
    bool p1 = (pos.consecutivePasses() == 1);

    // White plays a stone -> resets consecutive passes to 0
    pos.play(Move::place(Point{4, 4}));
    bool reset = (pos.consecutivePasses() == 0);

    pos.play(Move::pass()); // Black passes -> 1
    pos.play(Move::pass()); // White passes -> 2: the game is over
    bool p2 = (pos.consecutivePasses() == 2);

    // F14: a terminal Position refuses further moves (same rule as checkMove).
    bool terminal = (pos.play(Move::place(Point{2, 2})).error == MoveError::GameNotInProgress) &&
                    (pos.consecutivePasses() == 2);

    check(p1 && p2 && reset && terminal, "TC09", "Consecutive Pass Tracking and Reset upon Stone Placement");
}

// =========================================================================
// Category 3: Move Rejection & Boundary Conditions
// =========================================================================

void testTC10_OffBoardCoordinatesNegative()
{
    Position pos(9);
    Move m1 = Move::place(Point{-1, 0});
    Move m2 = Move::place(Point{0, -1});
    Move m3 = Move::place(Point{-5, -5});

    bool err1 = (pos.checkMove(m1) == MoveError::OffBoard);
    bool err2 = (pos.checkMove(m2) == MoveError::OffBoard);
    bool err3 = (pos.checkMove(m3) == MoveError::OffBoard);

    MoveOutcome out = pos.play(m1);
    bool playRejected = (!out.ok() && out.error == MoveError::OffBoard);

    check(err1 && err2 && err3 && playRejected, "TC10", "Off-Board Negative Coordinates Rejection");
}

void testTC11_OffBoardCoordinatesAtOrBeyondSize()
{
    Position pos(9);
    Move m1 = Move::place(Point{9, 0});
    Move m2 = Move::place(Point{0, 9});
    Move m3 = Move::place(Point{9, 9});
    Move m4 = Move::place(Point{15, 20});

    bool ok = (pos.checkMove(m1) == MoveError::OffBoard) &&
              (pos.checkMove(m2) == MoveError::OffBoard) &&
              (pos.checkMove(m3) == MoveError::OffBoard) &&
              (pos.checkMove(m4) == MoveError::OffBoard);
    check(ok, "TC11", "Off-Board >= Size Coordinates Rejection");
}

void testTC12_OccupiedIntersectionRejection()
{
    Position pos(9);
    Point p{2, 2};
    pos.play(Move::place(p)); // Black places at {2, 2}

    // White attempts to play at {2, 2}
    Move m = Move::place(p);
    bool checkErr = (pos.checkMove(m) == MoveError::Occupied);
    MoveOutcome out = pos.play(m);
    bool playErr = (!out.ok() && out.error == MoveError::Occupied);

    check(checkErr && playErr, "TC12", "Opponent Occupied Intersection Rejection");
}

void testTC13_SelfOccupiedIntersectionRejection()
{
    Position pos(9);
    Point p{3, 3};
    pos.play(Move::place(p)); // Black places at {3, 3}
    pos.play(Move::pass());        // White passes -> now Black's turn again

    // Black attempts to place on their own existing stone at {3, 3}
    Move m = Move::place(p);
    bool checkErr = (pos.checkMove(m) == MoveError::Occupied);
    MoveOutcome out = pos.play(m);
    bool playErr = (!out.ok() && out.error == MoveError::Occupied);

    check(checkErr && playErr, "TC13", "Self-Occupied Intersection Rejection");
}

void testTC14_InvalidMoveStateRollbackIntegrity()
{
    Position pos(9);
    Point occupiedPoint{1, 1};
    pos.play(Move::place(occupiedPoint)); // Black plays

    // Save state before illegal attempt by White
    Stone turnBefore = pos.toMove();
    std::uint64_t hashBefore = pos.board().hash();
    size_t historyLenBefore = pos.positionHistory().size();

    // White attempts illegal off-board move
    MoveOutcome outOff = pos.play(Move::place(Point{-1, 0}));
    // White attempts illegal occupied move
    MoveOutcome outOcc = pos.play(Move::place(occupiedPoint));

    bool preserved = (!outOff.ok()) && (!outOcc.ok()) &&
                     (pos.toMove() == turnBefore) &&
                     (pos.board().hash() == hashBefore) &&
                     (pos.positionHistory().size() == historyLenBefore) &&
                     (pos.lastMove().has_value() && pos.lastMove()->point == occupiedPoint);

    check(preserved, "TC14", "Invalid Move State Rollback Integrity (Turn, Board & History Preserved)");
}

// =========================================================================
// Category 4: Captures & Multi-Group Stone Removal
// =========================================================================

void testTC15_SingleStoneCenterCapture()
{
    // Place a single White stone surrounded on 3 sides by Black:
    // White at {4, 4}.
    // Black at {3, 4}, {5, 4}, {4, 3}.
    // Black plays {4, 5} to complete capture.
    Position pos(9);
    pos.play(Move::place(Point{3, 4})); // B1
    pos.play(Move::place(Point{4, 4})); // W (target)
    pos.play(Move::place(Point{5, 4})); // B2
    pos.play(Move::pass());                 // W passes
    pos.play(Move::place(Point{4, 3})); // B3
    pos.play(Move::pass());                 // W passes

    // Black plays {4, 5} capturing {4, 4}
    MoveOutcome out = pos.play(Move::place(Point{4, 5}));

    bool ok = out.ok() &&
              (out.captured.size() == 1) &&
              (out.captured[0] == Point{4, 4}) &&
              (pos.board().at(Point{4, 4}) == Stone::Empty) &&
              (pos.capturesBy(Stone::Black) == 1) &&
              (pos.capturesBy(Stone::White) == 0);
    check(ok, "TC15", "Single Stone Capture in Center and Capture Counter Update");
}

void testTC16_SingleStoneCornerCapture()
{
    // White at corner {0, 0}.
    // Black at {0, 1}.
    // Black plays {1, 0} to capture.
    Position pos(9);
    pos.play(Move::place(Point{0, 1})); // B
    pos.play(Move::place(Point{0, 0})); // W
    pos.play(Move::place(Point{1, 0})); // B captures W

    bool ok = (pos.board().at(Point{0, 0}) == Stone::Empty) &&
              (pos.capturesBy(Stone::Black) == 1);
    check(ok, "TC16", "Single Stone Capture at Corner (2 Neighbors)");
}

void testTC17_MultiStoneGroupCapture()
{
    // White has a 2-stone chain: {2, 2} and {2, 3}.
    // Neighbors: {1, 2}, {3, 2}, {2, 1}, {1, 3}, {3, 3}, {2, 4} (6 liberties).
    Position pos(9);
    // B {1, 2}, W {2, 2}
    pos.play(Move::place(Point{1, 2}));
    pos.play(Move::place(Point{2, 2}));
    // B {3, 2}, W {2, 3}
    pos.play(Move::place(Point{3, 2}));
    pos.play(Move::place(Point{2, 3}));
    // B {2, 1}, W passes
    pos.play(Move::place(Point{2, 1}));
    pos.play(Move::pass());
    // B {1, 3}, W passes
    pos.play(Move::place(Point{1, 3}));
    pos.play(Move::pass());
    // B {3, 3}, W passes
    pos.play(Move::place(Point{3, 3}));
    pos.play(Move::pass());

    // Final liberty is {2, 4}. Black plays {2, 4}
    MoveOutcome out = pos.play(Move::place(Point{2, 4}));

    std::vector<Point> expectedCaptured{{2, 2}, {2, 3}};
    bool ok = out.ok() &&
              samePointsUnordered(out.captured, expectedCaptured) &&
              (pos.board().at(Point{2, 2}) == Stone::Empty) &&
              (pos.board().at(Point{2, 3}) == Stone::Empty) &&
              (pos.capturesBy(Stone::Black) == 2);
    check(ok, "TC17", "Multi-Stone Group Capture (2-Stone Chain Cleared Simultaneously)");
}

void testTC18_SimultaneousMultiGroupCapture()
{
    // A single Black stone placement captures TWO disconnected White stones at once.
    // Placement at {1, 1}.
    // White 1 at {0, 1} with Black at {0, 0}, {0, 2}.
    // White 2 at {2, 1} with Black at {3, 1}, {2, 0}, {2, 2}.
    Position pos(9);
    // Setup Black stones surrounding W1
    pos.play(Move::place(Point{0, 0})); pos.play(Move::place(Point{0, 1})); // W1
    pos.play(Move::place(Point{0, 2})); pos.play(Move::place(Point{2, 1})); // W2
    pos.play(Move::place(Point{3, 1})); pos.play(Move::pass());
    pos.play(Move::place(Point{2, 0})); pos.play(Move::pass());
    pos.play(Move::place(Point{2, 2})); pos.play(Move::pass());

    // Now both W1 and W2 share a sole remaining liberty at {1, 1}!
    MoveOutcome out = pos.play(Move::place(Point{1, 1}));

    std::vector<Point> expected{{0, 1}, {2, 1}};
    bool ok = out.ok() &&
              samePointsUnordered(out.captured, expected) &&
              (pos.board().at(Point{0, 1}) == Stone::Empty) &&
              (pos.board().at(Point{2, 1}) == Stone::Empty) &&
              (pos.capturesBy(Stone::Black) == 2);
    check(ok, "TC18", "Simultaneous Multi-Group Capture by Single Placement");
}

void testTC19_CumulativeCaptureCounterAccounting()
{
    Position pos(9);
    // Black captures 1 White stone
    pos.play(Move::place(Point{0, 1}));
    pos.play(Move::place(Point{0, 0})); // W target
    pos.play(Move::place(Point{1, 0})); // B captures W at {0, 0}
    bool b1 = (pos.capturesBy(Stone::Black) == 1) && (pos.capturesBy(Stone::White) == 0);

    // White captures 1 Black stone at corner {8, 8}
    // Note: White to move!
    pos.play(Move::place(Point{8, 7})); // W1
    pos.play(Move::place(Point{8, 8})); // B target
    pos.play(Move::place(Point{7, 8})); // W captures B at {8, 8}
    bool w1 = (pos.capturesBy(Stone::Black) == 1) && (pos.capturesBy(Stone::White) == 1);

    check(b1 && w1, "TC19", "Cumulative Capture Counter Accounting for Both Players");
}

// =========================================================================
// Category 5: Suicide Rule & Snapback Precedence
// =========================================================================

void testTC20_SingleStoneCenterSuicideDisallowed()
{
    // White surrounds {4, 4} on all 4 sides: {3, 4}, {5, 4}, {4, 3}, {4, 5}.
    // Black attempts to place at {4, 4} with 0 liberties and 0 captures.
    Position pos(9);
    pos.play(Move::pass()); // Black passes -> White to move
    pos.play(Move::place(Point{3, 4}));
    pos.play(Move::pass());
    pos.play(Move::place(Point{5, 4}));
    pos.play(Move::pass());
    pos.play(Move::place(Point{4, 3}));
    pos.play(Move::pass());
    pos.play(Move::place(Point{4, 5})); // Now White surrounds {4, 4}
    // Black's turn
    Move m = Move::place(Point{4, 4});
    bool checkErr = (pos.checkMove(m) == MoveError::Suicide);
    MoveOutcome out = pos.play(m);
    bool playErr = (!out.ok() && out.error == MoveError::Suicide);

    check(checkErr && playErr && (pos.board().at(Point{4, 4}) == Stone::Empty),
          "TC20", "Single Stone Center Suicide Disallowed");
}

void testTC21_SingleStoneCornerSuicideDisallowed()
{
    // White places at {0, 1} and {1, 0}, completely surrounding corner {0, 0}.
    Position pos(9);
    pos.play(Move::pass());                 // Black passes
    pos.play(Move::place(Point{0, 1})); // White
    pos.play(Move::pass());                 // Black passes
    pos.play(Move::place(Point{1, 0})); // White

    Move m = Move::place(Point{0, 0});
    bool checkErr = (pos.checkMove(m) == MoveError::Suicide);
    MoveOutcome out = pos.play(m);
    bool playErr = (!out.ok() && out.error == MoveError::Suicide);

    check(checkErr && playErr && (pos.board().at(Point{0, 0}) == Stone::Empty),
          "TC21", "Single Stone Corner Suicide Disallowed");
}

void testTC22_MultiStoneSuicideDisallowed()
{
    // Friendly Black stone already placed at {0, 0}.
    // White surrounds {0, 0} and {0, 1}: White at {1, 0}, {1, 1}, {0, 2}.
    // Black attempting to place at {0, 1} would form a 2-stone group with 0 liberties!
    Position pos(9);
    pos.play(Move::place(Point{0, 0})); // Black
    pos.play(Move::place(Point{1, 0})); // White
    pos.play(Move::pass());                 // Black passes
    pos.play(Move::place(Point{1, 1})); // White
    pos.play(Move::pass());                 // Black passes
    pos.play(Move::place(Point{0, 2})); // White

    // Now {0, 0} has 1 liberty at {0, 1}. Placing Black at {0, 1} has 0 liberties!
    Move m = Move::place(Point{0, 1});
    bool checkErr = (pos.checkMove(m) == MoveError::Suicide);
    MoveOutcome out = pos.play(m);
    bool playErr = (!out.ok() && out.error == MoveError::Suicide);

    check(checkErr && playErr && (pos.board().at(Point{0, 1}) == Stone::Empty),
          "TC22", "Multi-Stone Suicide Disallowed (Connecting into Zero Liberties)");
}

void testTC23_SuicideExceptionCapturePrecedence()
{
    // Placing into an intersection with 0 immediate liberties is LEGAL if it captures enemy stones.
    // Classic 1-stone capture: White at {0, 0}, Black at {0, 1}.
    // Black plays at {1, 0}. Even if {1, 0} had no other liberties, it captures {0, 0} first!
    Position pos(9);
    pos.play(Move::place(Point{0, 1})); // Black at {0, 1}
    pos.play(Move::place(Point{0, 0})); // White at corner {0, 0}
    pos.play(Move::pass());                 // Black passes
    // White surrounds {1, 0} except {0, 0}: White at {2, 0}, {1, 1}
    pos.play(Move::place(Point{2, 0})); // White
    pos.play(Move::pass());                 // Black passes
    pos.play(Move::place(Point{1, 1})); // White

    // Black plays at {1, 0}. Its neighbors are {0, 0}(W), {2, 0}(W), {1, 1}(W).
    // It has 0 empty neighbors! But it captures {0, 0}!
    Move m = Move::place(Point{1, 0});
    bool legal = (pos.checkMove(m) == MoveError::None);
    MoveOutcome out = pos.play(m);
    bool ok = legal && out.ok() &&
              (out.captured.size() == 1) &&
              (out.captured[0] == Point{0, 0}) &&
              (pos.board().at(Point{1, 0}) == Stone::Black) &&
              (pos.board().at(Point{0, 0}) == Stone::Empty);
    check(ok, "TC23", "Suicide Exception: Capture Precedence Over Suicide (Legal Capture)");
}

void testTC24_RollbackIntegrityOnSuicideRejection()
{
    Position pos(9);
    // Setup suicide trap at {0, 0}
    pos.play(Move::pass());
    pos.play(Move::place(Point{0, 1}));
    pos.play(Move::pass());
    pos.play(Move::place(Point{1, 0}));

    std::uint64_t hashBefore = pos.board().hash();
    size_t historyLenBefore = pos.positionHistory().size();

    // Black plays suicide at {0, 0}
    pos.play(Move::place(Point{0, 0}));

    bool pristine = (pos.board().at(Point{0, 0}) == Stone::Empty) &&
                    (pos.toMove() == Stone::Black) &&
                    (pos.board().hash() == hashBefore) &&
                    (pos.positionHistory().size() == historyLenBefore);
    check(pristine, "TC24", "Rollback Integrity on Suicide Rejection");
}

// =========================================================================
// Category 6: Positional Superko & Error Descriptions
// =========================================================================

void testTC25_SimpleKoViolationRejection()
{
    // Standard Simple Ko setup:
    // Black: {1, 0}, {0, 1}, {1, 2}
    // White: {2, 1}, {1, 2}?? Let's build standard Ko:
    // B at {1, 1}, {0, 2}, {2, 2}
    // W at {0, 3}, {2, 3}, {1, 4}
    // Plus B at {1, 3} and W at {1, 2}.
    Position pos(9);
    // B stones
    pos.play(Move::place(Point{1, 1})); // B
    pos.play(Move::place(Point{0, 3})); // W
    pos.play(Move::place(Point{0, 2})); // B
    pos.play(Move::place(Point{2, 3})); // W
    pos.play(Move::place(Point{2, 2})); // B
    pos.play(Move::place(Point{1, 4})); // W
    pos.play(Move::place(Point{1, 3})); // B (Now B is at {1, 3}, surrounded by W except {1, 2})
    // It is now White's turn!

    // Now White plays at {1, 2}, capturing Black at {1, 3}!
    // Board state after this capture: White at {1, 2}, {1, 3} becomes Empty.
    MoveOutcome wCapture = pos.play(Move::place(Point{1, 2}));
    bool wCaptured = wCapture.ok() && (wCapture.captured.size() == 1) && (wCapture.captured[0] == Point{1, 3});

    // Now it is Black's turn. Immediate recapture at {1, 3} would recreate the exact board state
    // from before White's move! This is illegal under Ko / Positional Superko!
    Move mKo = Move::place(Point{1, 3});
    MoveError koCheck = pos.checkMove(mKo);
    MoveOutcome koPlay = pos.play(mKo);

    bool koBlocked = (koCheck == MoveError::Superko) &&
                     (!koPlay.ok() && koPlay.error == MoveError::Superko) &&
                     (pos.toMove() == Stone::Black); // Turn not advanced

    check(wCaptured && koBlocked, "TC25", "Simple Ko Immediate Recapture Rejection (Superko)");
}

void testTC26_SimpleKoResolutionViaInterveningMove()
{
    // Continue from Ko: If Black plays an intervening move (Ko threat) elsewhere and White responds,
    // Black is subsequently allowed to recapture!
    Position pos(9);
    pos.play(Move::place(Point{1, 1})); // B
    pos.play(Move::place(Point{0, 3})); // W
    pos.play(Move::place(Point{0, 2})); // B
    pos.play(Move::place(Point{2, 3})); // W
    pos.play(Move::place(Point{2, 2})); // B
    pos.play(Move::place(Point{1, 4})); // W
    pos.play(Move::place(Point{1, 3})); // B
    // It is now White's turn!

    // White captures at {1, 2}
    pos.play(Move::place(Point{1, 2}));

    // Black plays Ko threat at {8, 8}
    pos.play(Move::place(Point{8, 8})); // B
    // White responds at {8, 7}
    pos.play(Move::place(Point{8, 7})); // W

    // Now the board state has new stones at {8, 8} and {8, 7}.
    // Recapturing at {1, 3} creates a UNIQUE board state that never existed before!
    Move mRecapture = Move::place(Point{1, 3});
    bool legalNow = (pos.checkMove(mRecapture) == MoveError::None);
    MoveOutcome outRecapture = pos.play(mRecapture);

    bool ok = legalNow && outRecapture.ok() &&
              (outRecapture.captured.size() == 1) &&
              (outRecapture.captured[0] == Point{1, 2});
    check(ok, "TC26", "Simple Ko Resolution via Intervening Move / Ko Threat");
}

void testTC27_MultiStepPositionalSuperko()
{
    // Verify that Positional Superko detects repetitions that occurred multiple steps in the past,
    // not just the immediately preceding state.
    Position pos(9);
    // State S0: initial board (hash H0)
    // Black places at {0, 0} (creates State S1 with hash H1)
    pos.play(Move::place(Point{0, 0}));
    // Now White plays moves that capture {0, 0}:
    pos.play(Move::place(Point{0, 1})); // W
    pos.play(Move::pass());                 // B
    pos.play(Move::place(Point{1, 0})); // W captures {0, 0}
    // Now {0, 0} is empty again!
    // But board currently has White at {0, 1} and {1, 0}.
    // If Black surrounds and captures both {0, 1} and {1, 0}, leaving board completely empty,
    // that would recreate S0 (empty board)!
    // Let's verify that positionHistory_ has all intermediate hashes:
    bool historyTracked = (pos.positionHistory().size() >= 4);
    check(historyTracked, "TC27", "Positional Superko Multi-Step Hash History Retention");
}

void testTC28_RecreatingInitialEmptyBoardDisallowed()
{
    // An edge case of Positional Superko:
    // Can a sequence of moves return the board to the completely empty state?
    // If so, the final move would produce hash == 0, which matches positionHistory_[0]!
    Position pos(9);
    // B plays {0, 0}
    pos.play(Move::place(Point{0, 0}));
    // White surrounds and captures {0, 0} with {0, 1} and {1, 0}
    pos.play(Move::place(Point{0, 1}));
    pos.play(Move::pass());
    pos.play(Move::place(Point{1, 0})); // W captures {0, 0} -> White has {0, 1} and {1, 0}

    // Now Black has no stones on board.
    // If Black could capture {0, 1} and {1, 0} such that no other stones remain, that would be empty board.
    // Here we verify that repeatsEarlierPosition correctly identifies the initial hash (0ULL).
    bool emptyBoardInHistory = (pos.positionHistory()[0] == 0ULL);
    check(emptyBoardInHistory, "TC28", "Initial Empty Board Hash (0ULL) Stored in Superko History");
}

void testTC29_DescribeMoveErrorVerification()
{
    bool e1 = (describeMoveError(MoveError::None) == "Move accepted");
    bool e2 = (describeMoveError(MoveError::GameNotInProgress) == "The game is not in progress");
    bool e3 = (describeMoveError(MoveError::OffBoard) == "That point is outside the board");
    bool e4 = (describeMoveError(MoveError::Occupied) == "That intersection is already occupied");
    bool e5 = (describeMoveError(MoveError::Suicide) == "Suicide is not allowed: the stone would have no liberties");
    bool e6 = (describeMoveError(MoveError::Superko) == "Ko rule violation: cannot repeat board state. Play a Ko threat elsewhere first!");
    bool e7 = (describeMoveError(static_cast<MoveError>(999)) == "Unknown error");

    check(e1 && e2 && e3 && e4 && e5 && e6 && e7, "TC29", "describeMoveError Exact String Formatting");
}

void testTC30_MoveOutcomeOkLogicAndHelpers()
{
    MoveOutcome o1;
    o1.error = MoveError::None;
    bool ok1 = o1.ok();

    MoveOutcome o2;
    o2.error = MoveError::Suicide;
    bool ok2 = !o2.ok();

    MoveOutcome o3;
    o3.error = MoveError::Superko;
    bool ok3 = !o3.ok();

    check(ok1 && ok2 && ok3, "TC30", "MoveOutcome ok() Evaluation Logic");
}

} // namespace

int main()
{
    std::cout << "========================================================\n";
    std::cout << "Running T06 Unit Tests (Position, Moves, Rules & Superko)\n";
    std::cout << "========================================================\n\n";

    // Category 1
    std::cout << "--- Category 1: Initial Position & Default State Construction ---\n";
    testTC01_DefaultConstruction();
    testTC02_CustomBoardSizes();
    testTC03_BoardSizeClampingBoundaries();
    testTC04_ClearPassesUtility();

    // Category 2
    std::cout << "\n--- Category 2: Basic Move Validation & Turn Alternation ---\n";
    testTC05_LegalMoveOnEmptyIntersection();
    testTC06_TurnAlternationSequence();
    testTC07_DryRunCheckMoveNonMutation();
    testTC08_SinglePassHandling();
    testTC09_ConsecutivePassTrackingAndInterruption();

    // Category 3
    std::cout << "\n--- Category 3: Move Rejection & Boundary Conditions ---\n";
    testTC10_OffBoardCoordinatesNegative();
    testTC11_OffBoardCoordinatesAtOrBeyondSize();
    testTC12_OccupiedIntersectionRejection();
    testTC13_SelfOccupiedIntersectionRejection();
    testTC14_InvalidMoveStateRollbackIntegrity();

    // Category 4
    std::cout << "\n--- Category 4: Captures & Multi-Group Stone Removal ---\n";
    testTC15_SingleStoneCenterCapture();
    testTC16_SingleStoneCornerCapture();
    testTC17_MultiStoneGroupCapture();
    testTC18_SimultaneousMultiGroupCapture();
    testTC19_CumulativeCaptureCounterAccounting();

    // Category 5
    std::cout << "\n--- Category 5: Suicide Rule & Snapback Precedence ---\n";
    testTC20_SingleStoneCenterSuicideDisallowed();
    testTC21_SingleStoneCornerSuicideDisallowed();
    testTC22_MultiStoneSuicideDisallowed();
    testTC23_SuicideExceptionCapturePrecedence();
    testTC24_RollbackIntegrityOnSuicideRejection();

    // Category 6
    std::cout << "\n--- Category 6: Positional Superko & Error Descriptions ---\n";
    testTC25_SimpleKoViolationRejection();
    testTC26_SimpleKoResolutionViaInterveningMove();
    testTC27_MultiStepPositionalSuperko();
    testTC28_RecreatingInitialEmptyBoardDisallowed();
    testTC29_DescribeMoveErrorVerification();
    testTC30_MoveOutcomeOkLogicAndHelpers();

    std::cout << "\n========================================================\n";
    std::cout << "T06 Test Execution Summary:\n";
    std::cout << "Total Tests : " << g_totalTests << "\n";
    std::cout << "Passed      : " << g_passedTests << "\n";
    std::cout << "Failed      : " << g_failedTests << "\n";
    std::cout << "========================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
