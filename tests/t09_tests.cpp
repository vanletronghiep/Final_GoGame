// AI-assisted: see AI53 in markdown/AI_Usage.md

#include "Scoring.h"
#include "Board.h"
#include "Types.h"

#include <cmath>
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

bool approxEqual(double a, double b, double epsilon = 0.001)
{
    return std::fabs(a - b) < epsilon;
}

// =========================================================================
// Category 1: Clean Board & Trivial Baselines (TC01 - TC04)
// =========================================================================

void testTC01_EmptyBoardStandardKomi()
{
    Board board(9);
    std::vector<bool> deadStones(static_cast<std::size_t>(board.area()), false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 0) &&
              (score.whiteStones == 0) &&
              (score.blackTerritory == 0) &&
              (score.whiteTerritory == 0) &&
              (score.neutralPoints == 81) &&
              approxEqual(score.blackTotal, 0.0) &&
              approxEqual(score.whiteTotal, 7.5) &&
              (score.winner == Stone::White) &&
              approxEqual(score.margin(), 7.5);

    check(ok, "TC01", "Empty 9x9 board with standard komi 7.5",
          "All 81 cells are dame; White wins by komi");
}

void testTC02_EmptyBoardZeroKomiDraw()
{
    Board board(19);
    std::vector<bool> deadStones(static_cast<std::size_t>(board.area()), false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 0.0);

    bool ok = (score.blackStones == 0) &&
              (score.whiteStones == 0) &&
              (score.blackTerritory == 0) &&
              (score.whiteTerritory == 0) &&
              (score.neutralPoints == 361) &&
              approxEqual(score.blackTotal, 0.0) &&
              approxEqual(score.whiteTotal, 0.0) &&
              (score.winner == Stone::Empty) &&
              approxEqual(score.margin(), 0.0);

    check(ok, "TC02", "Empty 19x19 board with zero komi (Jigo/Draw)",
          "Score 0.0 vs 0.0; winner is Stone::Empty");
}

void testTC03_FullBoardBlackStones()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            board.set(Point{r, c}, Stone::Black);
        }
    }
    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 81) &&
              (score.whiteStones == 0) &&
              (score.blackTerritory == 0) &&
              (score.whiteTerritory == 0) &&
              (score.neutralPoints == 0) &&
              approxEqual(score.blackTotal, 81.0) &&
              approxEqual(score.whiteTotal, 7.5) &&
              (score.winner == Stone::Black) &&
              approxEqual(score.margin(), 73.5);

    check(ok, "TC03", "Full 9x9 board filled with Black stones",
          "Black total = 81.0, White total = 7.5");
}

void testTC04_FullBoardWhiteStones()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            board.set(Point{r, c}, Stone::White);
        }
    }
    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 0) &&
              (score.whiteStones == 81) &&
              (score.blackTerritory == 0) &&
              (score.whiteTerritory == 0) &&
              (score.neutralPoints == 0) &&
              approxEqual(score.blackTotal, 0.0) &&
              approxEqual(score.whiteTotal, 88.5) &&
              (score.winner == Stone::White) &&
              approxEqual(score.margin(), 88.5);

    check(ok, "TC04", "Full 9x9 board filled with White stones",
          "White total = 81 + 7.5 = 88.5");
}

// =========================================================================
// Category 2: Enclosed Territory & Ownership Mapping (TC05 - TC08)
// =========================================================================

void testTC05_CornerEnclosedEyeTerritory()
{
    Board board(9);
    // Black encloses corner (0, 0)
    board.set(Point{0, 1}, Stone::Black);
    board.set(Point{1, 0}, Stone::Black);
    // White stone placed in center so outer space touches both and becomes dame
    board.set(Point{4, 4}, Stone::White);

    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 2) &&
              (score.whiteStones == 1) &&
              (score.blackTerritory == 1) && // point (0, 0)
              (score.whiteTerritory == 0) &&
              (score.neutralPoints == 77) &&  // 81 - 2 - 1 - 1 = 77
              approxEqual(score.blackTotal, 3.0) &&
              approxEqual(score.whiteTotal, 8.5) &&
              (score.winner == Stone::White) &&
              (score.areaOwner[0] == Stone::Black); // (0, 0) is Black territory

    check(ok, "TC05", "Corner eye enclosed by Black",
          "(0,0) awarded to Black territory; outer region is neutral dame");
}

void testTC06_SymmetricalSplitBoardDameCorridor()
{
    Board board(9);
    // Black wall at col 3 (rows 0..8)
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
    }
    // White wall at col 5 (rows 0..8)
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 5}, Stone::White);
    }
    // Col 0, 1, 2 = 27 points behind Black wall
    // Col 4 = 9 points between walls (dame)
    // Col 6, 7, 8 = 27 points behind White wall

    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 9) &&
              (score.whiteStones == 9) &&
              (score.blackTerritory == 27) &&
              (score.whiteTerritory == 27) &&
              (score.neutralPoints == 9) &&
              approxEqual(score.blackTotal, 36.0) &&
              approxEqual(score.whiteTotal, 43.5) &&
              (score.winner == Stone::White) &&
              approxEqual(score.margin(), 7.5);

    check(ok, "TC06", "Symmetrical 9x9 split board with dame corridor",
          "Black: 9+27=36, White: 9+27+7.5=43.5, Dame: 9");
}

void testTC07_MultipleDisjointTerritories()
{
    Board board(9);
    // Black encloses Top-Left corner (0, 0)
    board.set(Point{0, 1}, Stone::Black);
    board.set(Point{1, 0}, Stone::Black);

    // Black encloses Bottom-Right corner (8, 8)
    board.set(Point{8, 7}, Stone::Black);
    board.set(Point{7, 8}, Stone::Black);

    // White stone in center
    board.set(Point{4, 4}, Stone::White);

    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.blackStones == 4) &&
              (score.whiteStones == 1) &&
              (score.blackTerritory == 2) && // (0,0) and (8,8)
              (score.neutralPoints == 74) && // 81 - 4 - 1 - 2 = 74
              approxEqual(score.blackTotal, 6.0) &&
              (score.areaOwner[0] == Stone::Black) &&
              (score.areaOwner[8 * 9 + 8] == Stone::Black);

    check(ok, "TC07", "Multiple disjoint territories for Black",
          "Both (0,0) and (8,8) independently identified as Black territory");
}

void testTC08_FullBoardAreaOwnerMapping()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool allMatch = true;
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            Stone expected = Stone::Empty;
            if (c <= 3) expected = Stone::Black;     // cols 0..2 territory, col 3 stone
            else if (c == 4) expected = Stone::Empty; // col 4 neutral dame
            else expected = Stone::White;            // col 5 stone, cols 6..8 territory

            if (score.areaOwner[r * 9 + c] != expected) {
                allMatch = false;
                break;
            }
        }
        if (!allMatch) break;
    }

    check(allMatch, "TC08", "Complete areaOwner grid mapping verification",
          "Every coordinate correctly assigned to Black, White, or Empty");
}

// =========================================================================
// Category 3: Dead Stone Resolution & Reallocation (TC09 - TC12)
// =========================================================================

void testTC09_DeadWhiteStoneInsideBlackTerritory()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    // Invading White stone inside Black territory at (1, 1)
    board.set(Point{1, 1}, Stone::White);

    std::vector<bool> deadStones(81, false);
    deadStones[1 * 9 + 1] = true; // Mark White stone dead

    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.deadWhiteStones == 1) &&
              (score.deadBlackStones == 0) &&
              (score.blackStones == 9) &&
              (score.whiteStones == 9) &&
              (score.blackTerritory == 27) && // 26 + 1 (freed by dead stone)
              (score.areaOwner[1 * 9 + 1] == Stone::Black) &&
              approxEqual(score.blackTotal, 36.0);

    check(ok, "TC09", "Dead White stone inside Black territory resolved",
          "Dead stone removed, counted, and reallocated to Black territory");
}

void testTC10_DeadBlackStoneInsideWhiteTerritory()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    // Invading Black stone inside White territory at (1, 7)
    board.set(Point{1, 7}, Stone::Black);

    std::vector<bool> deadStones(81, false);
    deadStones[1 * 9 + 7] = true; // Mark Black stone dead

    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.deadBlackStones == 1) &&
              (score.deadWhiteStones == 0) &&
              (score.whiteTerritory == 27) &&
              (score.areaOwner[1 * 9 + 7] == Stone::White) &&
              approxEqual(score.whiteTotal, 43.5);

    check(ok, "TC10", "Dead Black stone inside White territory resolved",
          "Dead stone removed, counted, and reallocated to White territory");
}

void testTC11_DeadStoneInNeutralDameArea()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    // Stone in the middle of dame corridor at (4, 4)
    board.set(Point{4, 4}, Stone::Black);

    std::vector<bool> deadStones(81, false);
    deadStones[4 * 9 + 4] = true;

    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.deadBlackStones == 1) &&
              (score.neutralPoints == 9) &&
              (score.blackTerritory == 27) &&
              (score.whiteTerritory == 27) &&
              (score.areaOwner[4 * 9 + 4] == Stone::Empty);

    check(ok, "TC11", "Dead stone in neutral dame corridor",
          "Removed dead stone reverts to neutral dame, awards 0 territory");
}

void testTC12_DeadFlagOnEmptyIntersectionIgnored()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> deadStones(81, false);
    deadStones[0 * 9 + 0] = true; // (0, 0) is empty

    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    bool ok = (score.deadBlackStones == 0) &&
              (score.deadWhiteStones == 0) &&
              (score.blackTerritory == 27);

    check(ok, "TC12", "Dead flag on empty intersection ignored",
          "No false dead stone increment on vacant intersection");
}

// =========================================================================
// Category 4: Robustness & Boundary Vector Sizes (TC13 - TC16)
// =========================================================================

void testTC13_EmptyDeadStonesVector()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> emptyDeadStones{}; // Size 0

    ScoreBreakdown score = scoreByArea(board, emptyDeadStones, 7.5);

    bool ok = (score.blackStones == 9) &&
              (score.whiteStones == 9) &&
              (score.blackTerritory == 27) &&
              (score.whiteTerritory == 27);

    check(ok, "TC13", "Empty deadStones vector robustness",
          "Safely handles size 0 deadStones vector without out-of-bounds crash");
}

void testTC14_TruncatedDeadStonesVector()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> truncatedDead(10, false); // Size 10 < 81

    ScoreBreakdown score = scoreByArea(board, truncatedDead, 7.5);

    bool ok = (score.blackStones == 9) &&
              (score.whiteStones == 9) &&
              (score.blackTerritory == 27);

    check(ok, "TC14", "Truncated deadStones vector robustness",
          "Vector with size < board.area() handled safely");
}

void testTC15_OversizedDeadStonesVector()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> oversizedDead(200, false); // Size 200 > 81

    ScoreBreakdown score = scoreByArea(board, oversizedDead, 7.5);

    bool ok = (score.blackStones == 9) &&
              (score.whiteStones == 9) &&
              (score.blackTerritory == 27);

    check(ok, "TC15", "Oversized deadStones vector robustness",
          "Vector with size > board.area() processed without overflow");
}

void testTC16_MinimalBoundaryBoard2x2()
{
    Board board(2);
    // (0,0), (0,1), (1,0) are Black. (1,1) is empty.
    board.set(Point{0, 0}, Stone::Black);
    board.set(Point{0, 1}, Stone::Black);
    board.set(Point{1, 0}, Stone::Black);

    std::vector<bool> deadStones(4, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 0.5);

    bool ok = (score.blackStones == 3) &&
              (score.whiteStones == 0) &&
              (score.blackTerritory == 1) &&
              (score.neutralPoints == 0) &&
              approxEqual(score.blackTotal, 4.0) &&
              approxEqual(score.whiteTotal, 0.5) &&
              (score.winner == Stone::Black);

    check(ok, "TC16", "Minimal 2x2 board boundary test",
          "(1,1) is Black territory; Black total = 4.0, White total = 0.5");
}

// =========================================================================
// Category 5: Komi Variations, Margins & Winner Declarations (TC17 - TC20)
// =========================================================================

void testTC17_DecisiveBlackWinWithMargin()
{
    Board board(9);
    // Cols 0..4 filled with Black (45 stones)
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c <= 4; ++c) {
            board.set(Point{r, c}, Stone::Black);
        }
    }
    // Col 5 is empty dame corridor (9 points, touches col 4 Black and col 6 White)
    // Cols 6..8 filled with White (27 stones)
    for (int r = 0; r < 9; ++r) {
        for (int c = 6; c <= 8; ++c) {
            board.set(Point{r, c}, Stone::White);
        }
    }

    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    // Black = 45 stones + 0 territory = 45.0
    // White = 27 stones + 0 territory + 7.5 komi = 34.5
    // Margin = 45.0 - 34.5 = 10.5
    bool ok = (score.blackStones == 45) &&
              (score.whiteStones == 27) &&
              (score.neutralPoints == 9) &&
              approxEqual(score.blackTotal, 45.0) &&
              approxEqual(score.whiteTotal, 34.5) &&
              (score.winner == Stone::Black) &&
              approxEqual(score.margin(), 10.5);

    check(ok, "TC17", "Decisive Black victory with margin calculation",
          "Black wins 45.0 vs 34.5, margin = 10.5");
}

void testTC18_DecisiveWhiteWinWithMargin()
{
    Board board(9);
    // Cols 0..2 filled with Black (27 stones)
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c <= 2; ++c) {
            board.set(Point{r, c}, Stone::Black);
        }
    }
    // Col 3 is empty dame corridor (9 points, touches col 2 Black and col 4 White)
    // Cols 4..8 filled with White (45 stones)
    for (int r = 0; r < 9; ++r) {
        for (int c = 4; c <= 8; ++c) {
            board.set(Point{r, c}, Stone::White);
        }
    }

    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 7.5);

    // Black = 27 stones + 0 territory = 27.0
    // White = 45 stones + 0 territory + 7.5 komi = 52.5
    // Margin = 52.5 - 27.0 = 25.5
    bool ok = (score.blackStones == 27) &&
              (score.whiteStones == 45) &&
              (score.neutralPoints == 9) &&
              approxEqual(score.blackTotal, 27.0) &&
              approxEqual(score.whiteTotal, 52.5) &&
              (score.winner == Stone::White) &&
              approxEqual(score.margin(), 25.5);

    check(ok, "TC18", "Decisive White victory with margin calculation",
          "White wins 52.5 vs 27.0, margin = 25.5");
}

void testTC19_ExactDrawJigoZeroKomi()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> deadStones(81, false);
    ScoreBreakdown score = scoreByArea(board, deadStones, 0.0);

    bool ok = approxEqual(score.blackTotal, 36.0) &&
              approxEqual(score.whiteTotal, 36.0) &&
              (score.winner == Stone::Empty) &&
              approxEqual(score.margin(), 0.0);

    check(ok, "TC19", "Exact Draw (Jigo) with zero komi",
          "Score 36.0 vs 36.0; winner is Stone::Empty; margin is 0.0");
}

void testTC20_NegativeHandicapKomi()
{
    Board board(9);
    for (int r = 0; r < 9; ++r) {
        board.set(Point{r, 3}, Stone::Black);
        board.set(Point{r, 5}, Stone::White);
    }
    std::vector<bool> deadStones(81, false);
    // Reverse komi of -5.5 (Black gives White a handicap compensation discount)
    ScoreBreakdown score = scoreByArea(board, deadStones, -5.5);

    // Black = 36.0, White = 36.0 - 5.5 = 30.5. Margin = 5.5. Winner = Black
    bool ok = approxEqual(score.blackTotal, 36.0) &&
              approxEqual(score.whiteTotal, 30.5) &&
              (score.winner == Stone::Black) &&
              approxEqual(score.margin(), 5.5);

    check(ok, "TC20", "Negative komi (handicap game compensation)",
          "Black: 36.0, White: 30.5, Black wins by 5.5");
}

} // namespace

int main()
{
    std::cout << "=================================================================\n";
    std::cout << "Running T09 Area Scoring Unit Tests (tests/t09_tests.cpp)\n";
    std::cout << "=================================================================\n";

    // Category 1
    testTC01_EmptyBoardStandardKomi();
    testTC02_EmptyBoardZeroKomiDraw();
    testTC03_FullBoardBlackStones();
    testTC04_FullBoardWhiteStones();

    // Category 2
    testTC05_CornerEnclosedEyeTerritory();
    testTC06_SymmetricalSplitBoardDameCorridor();
    testTC07_MultipleDisjointTerritories();
    testTC08_FullBoardAreaOwnerMapping();

    // Category 3
    testTC09_DeadWhiteStoneInsideBlackTerritory();
    testTC10_DeadBlackStoneInsideWhiteTerritory();
    testTC11_DeadStoneInNeutralDameArea();
    testTC12_DeadFlagOnEmptyIntersectionIgnored();

    // Category 4
    testTC13_EmptyDeadStonesVector();
    testTC14_TruncatedDeadStonesVector();
    testTC15_OversizedDeadStonesVector();
    testTC16_MinimalBoundaryBoard2x2();

    // Category 5
    testTC17_DecisiveBlackWinWithMargin();
    testTC18_DecisiveWhiteWinWithMargin();
    testTC19_ExactDrawJigoZeroKomi();
    testTC20_NegativeHandicapKomi();

    std::cout << "-----------------------------------------------------------------\n";
    std::cout << "Execution Summary: " << g_passedTests << "/" << g_totalTests << " passed";
    if (g_failedTests > 0) {
        std::cout << " (" << g_failedTests << " FAILED)";
    }
    std::cout << "\n=================================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
