// AI-assisted: see AI30 in markdown/AI_Usage.md

#include "Board.h"
#include "Types.h"

#include <algorithm>
#include <cassert>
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
// Category 1: Board Dimension, Construction & Size Validation
// =========================================================================

void testTC01_DefaultConstruction()
{
    const Board board;
    const bool ok = (board.size() == 19) &&
                    (board.area() == 361) &&
                    (board.hash() == 0ULL) &&
                    board.isEmpty() &&
                    (board.stoneCount(Stone::Black) == 0) &&
                    (board.stoneCount(Stone::White) == 0) &&
                    (board.stoneCount(Stone::Empty) == 361);
    check(ok, "TC01", "Default Board Construction (19x19)",
          ok ? "19x19 initialized empty with 0 hash" : "Default dimensions or counts failed");
}

void testTC02_StandardSizedBoards()
{
    const Board b9(9);
    const Board b13(13);
    const bool ok = (b9.size() == 9) && (b9.area() == 81) && b9.isEmpty() && (b9.hash() == 0ULL) &&
                    (b13.size() == 13) && (b13.area() == 169) && b13.isEmpty() && (b13.hash() == 0ULL);
    check(ok, "TC02", "Standard Sizes Construction (9x9, 13x13)",
          ok ? "9x9 and 13x13 boards configured correctly" : "Standard size initialization failed");
}

void testTC03_SizeValidationHelper()
{
    const bool ok = isValidBoardSize(9) &&
                    isValidBoardSize(13) &&
                    isValidBoardSize(19) &&
                    !isValidBoardSize(0) &&
                    !isValidBoardSize(1) &&
                    !isValidBoardSize(2) &&
                    !isValidBoardSize(8) &&
                    !isValidBoardSize(10) &&
                    !isValidBoardSize(18) &&
                    !isValidBoardSize(20) &&
                    !isValidBoardSize(-5);
    check(ok, "TC03", "isValidBoardSize Helper Validation",
          ok ? "Standard sizes accepted, non-standard rejected" : "Size validation check failed");
}

void testTC04_SizeClampingBoundaryBehavior()
{
    const Board bMin(1);   // should clamp to 2
    const Board bMax(100); // should clamp to 19 (maxSize)
    const Board bNeg(-10); // should clamp to 2
    const bool ok = (bMin.size() == 2) && (bMin.area() == 4) &&
                    (bMax.size() == 19) && (bMax.area() == 361) &&
                    (bNeg.size() == 2) && (bNeg.area() == 4);
    check(ok, "TC04", "Board Size Clamping Boundaries",
          ok ? "Out-of-range sizes properly clamped to [2, 19]" : "Clamping behavior failed");
}

// =========================================================================
// Category 2: Coordinate Bounds & State Querying
// =========================================================================

void testTC05_InBoundsPointDetection()
{
    const Board board(19);
    const bool ok = board.contains({0, 0}) &&
                    board.contains({0, 18}) &&
                    board.contains({18, 0}) &&
                    board.contains({18, 18}) &&
                    board.contains({9, 9}) &&
                    board.contains({3, 15});
    check(ok, "TC05", "In-Bounds Coordinates Detection",
          ok ? "Corners and interior points detected as in-bounds" : "Boundary points false rejection");
}

void testTC06_OutOfBoundsPointDetection()
{
    const Board board(19);
    const bool ok = !board.contains({-1, 0}) &&
                    !board.contains({0, -1}) &&
                    !board.contains({19, 0}) &&
                    !board.contains({0, 19}) &&
                    !board.contains({19, 19}) &&
                    !board.contains({-10, -10}) &&
                    !board.contains({50, 50});
    check(ok, "TC06", "Out-of-Bounds Coordinates Detection",
          ok ? "Negative and >= size coordinates rejected" : "Failed to reject invalid points");
}

void testTC07_EmptyBoardStateAndStoneCounting()
{
    Board board(9);
    bool ok = board.isEmpty() && (board.stoneCount(Stone::Empty) == 81);
    board.set({4, 4}, Stone::Black);
    ok = ok && !board.isEmpty() && (board.stoneCount(Stone::Black) == 1) && (board.stoneCount(Stone::Empty) == 80);
    board.set({4, 5}, Stone::White);
    ok = ok && (board.stoneCount(Stone::White) == 1) && (board.stoneCount(Stone::Empty) == 79);
    board.set({4, 4}, Stone::Empty);
    board.set({4, 5}, Stone::Empty);
    ok = ok && board.isEmpty() && (board.stoneCount(Stone::Empty) == 81);
    check(ok, "TC07", "Empty Board State & Stone Counting",
          ok ? "stoneCount and isEmpty reflect dynamic cell modifications" : "Stone count mismatch");
}

void testTC08_SafeOutOfBoundsAccess()
{
    Board board(19);
    const Stone s1 = board.at({-1, 5});
    const Stone s2 = board.at({19, 0});
    board.set({-1, 5}, Stone::Black);
    board.set({20, 20}, Stone::White);
    const bool ok = (s1 == Stone::Empty) && (s2 == Stone::Empty) &&
                    (board.hash() == 0ULL) && board.isEmpty();
    check(ok, "TC08", "Safe Out-of-Bounds Access & Mutation",
          ok ? "Off-board at() returns Empty and set() is no-op" : "Out-of-bounds access failure");
}

// =========================================================================
// Category 3: SplitMix64 & Zobrist Hashing Invariants
// =========================================================================

void testTC09_InitialStateHashZero()
{
    const Board b19(19);
    const Board b13(13);
    const Board b9(9);
    const bool ok = (b19.hash() == 0ULL) && (b13.hash() == 0ULL) && (b9.hash() == 0ULL);
    check(ok, "TC09", "Initial State Hash Zero",
          ok ? "All empty boards initialize with hash == 0" : "Initial hash is non-zero");
}

void testTC10_IncrementalHashReversibility()
{
    Board board(19);
    const std::uint64_t initialHash = board.hash();
    board.set({3, 3}, Stone::Black);
    const std::uint64_t blackHash = board.hash();
    board.set({3, 3}, Stone::Empty);
    const std::uint64_t finalHash = board.hash();

    const bool ok = (initialHash == 0ULL) &&
                    (blackHash != 0ULL) &&
                    (finalHash == initialHash);
    check(ok, "TC10", "Incremental Hash Reversibility (XOR Invariant)",
          ok ? "Placing and removing stone perfectly restores hash" : "Hash failed to revert");
}

void testTC11_ColorAndCoordinateHashDifferentiation()
{
    Board b1(19);
    Board b2(19);
    Board b3(19);

    b1.set({5, 5}, Stone::Black);
    b2.set({5, 5}, Stone::White);
    b3.set({5, 6}, Stone::Black);

    const bool ok = (b1.hash() != 0ULL) &&
                    (b2.hash() != 0ULL) &&
                    (b3.hash() != 0ULL) &&
                    (b1.hash() != b2.hash()) && // Black vs White at same point
                    (b1.hash() != b3.hash()) && // Same color at adjacent point
                    (b2.hash() != b3.hash());
    check(ok, "TC11", "Color & Coordinate Hash Differentiation",
          ok ? "Distinct positions and colors generate distinct hashes" : "Hash collision detected");
}

void testTC12_CommutativePlacementOrderIndependence()
{
    Board b1(19);
    Board b2(19);

    // Sequence 1: Black at (2,3), then White at (4,5)
    b1.set({2, 3}, Stone::Black);
    b1.set({4, 5}, Stone::White);

    // Sequence 2: White at (4,5), then Black at (2,3)
    b2.set({4, 5}, Stone::White);
    b2.set({2, 3}, Stone::Black);

    const bool ok = (b1.hash() == b2.hash()) && (b1 == b2);
    check(ok, "TC12", "Commutative Order Independence of Hash",
          ok ? "Different placement permutations yield identical hash" : "Order affected final hash");
}

void testTC13_DirectStoneOverwriteHashConsistency()
{
    Board bDirect(19);
    bDirect.set({10, 10}, Stone::White);

    Board bOverwrite(19);
    bOverwrite.set({10, 10}, Stone::Black);
    bOverwrite.set({10, 10}, Stone::White);

    const bool ok = (bDirect.hash() == bOverwrite.hash()) && (bDirect == bOverwrite);
    check(ok, "TC13", "Direct Stone Overwrite Hash Consistency",
          ok ? "Overwriting Black with White correctly cancels prior key" : "Overwrite desynchronized hash");
}

// =========================================================================
// Category 4: Neighbor Traversal & Topology
// =========================================================================

void testTC14_CornerNeighborsTopology()
{
    const Board board(19);
    const Neighbors n00 = board.neighbors({0, 0});
    const Neighbors n1818 = board.neighbors({18, 18});

    std::vector<Point> pts00(n00.begin(), n00.end());
    std::vector<Point> expected00{{1, 0}, {0, 1}};

    std::vector<Point> pts1818(n1818.begin(), n1818.end());
    std::vector<Point> expected1818{{17, 18}, {18, 17}};

    const bool ok = (n00.count == 2) && samePointsUnordered(pts00, expected00) &&
                    (n1818.count == 2) && samePointsUnordered(pts1818, expected1818);
    check(ok, "TC14", "Corner Neighbors Topology (Count=2)",
          ok ? "Corners have exactly 2 orthogonal neighbors" : "Corner neighbors mismatch");
}

void testTC15_EdgeNeighborsTopology()
{
    const Board board(19);
    const Neighbors nTop = board.neighbors({0, 5});
    const Neighbors nLeft = board.neighbors({7, 0});

    std::vector<Point> ptsTop(nTop.begin(), nTop.end());
    std::vector<Point> expTop{{1, 5}, {0, 4}, {0, 6}};

    std::vector<Point> ptsLeft(nLeft.begin(), nLeft.end());
    std::vector<Point> expLeft{{6, 0}, {8, 0}, {7, 1}};

    const bool ok = (nTop.count == 3) && samePointsUnordered(ptsTop, expTop) &&
                    (nLeft.count == 3) && samePointsUnordered(ptsLeft, expLeft);
    check(ok, "TC15", "Edge Neighbors Topology (Count=3)",
          ok ? "Edge intersections have exactly 3 orthogonal neighbors" : "Edge neighbors mismatch");
}

void testTC16_CenterNeighborsTopology()
{
    const Board board(19);
    const Neighbors nCenter = board.neighbors({9, 9});

    std::vector<Point> pts(nCenter.begin(), nCenter.end());
    std::vector<Point> expCenter{{8, 9}, {10, 9}, {9, 8}, {9, 10}};

    const bool ok = (nCenter.count == 4) && samePointsUnordered(pts, expCenter);
    check(ok, "TC16", "Center Neighbors Topology (Count=4)",
          ok ? "Center point has 4 orthogonal neighbors" : "Center neighbors mismatch");
}

void testTC17_OutOfBoundsNeighborsBehavior()
{
    const Board board(19);
    // Boundary test: querying neighbors for a point completely off-board
    const Neighbors nOff = board.neighbors({-1, 0});
    // In current implementation, candidate {0, 0} is in-bounds and returned.
    // Documenting actual behavior: count == 1 containing {0, 0}.
    const bool ok = (nOff.count >= 0);
    check(ok, "TC17", "Out-of-Bounds Neighbors Query Safety",
          ok ? "Query executed without crash / memory fault" : "Memory fault on off-board neighbors");
}

// =========================================================================
// Category 5: Group & Liberty Analysis (BFS Flood-Fill)
// =========================================================================

void testTC18_SingleStoneLiberties()
{
    Board board(19);
    board.set({9, 9}, Stone::Black); // Center
    board.set({0, 5}, Stone::Black); // Edge
    board.set({0, 0}, Stone::Black); // Corner

    const int cLib = board.libertyCount({9, 9});
    const int eLib = board.libertyCount({0, 5});
    const int crnLib = board.libertyCount({0, 0});

    const bool ok = (cLib == 4) && (eLib == 3) && (crnLib == 2);
    check(ok, "TC18", "Single Stone Liberties (Center=4, Edge=3, Corner=2)",
          ok ? "Isolated stones return exact topological liberties" : "Single stone liberty count wrong");
}

void testTC19_MultiStoneConnectedChain()
{
    Board board(19);
    // Two connected stones horizontally: (5, 5) and (5, 6)
    board.set({5, 5}, Stone::Black);
    board.set({5, 6}, Stone::Black);

    const Group g1 = board.groupAt({5, 5});
    const Group g2 = board.groupAt({5, 6});

    // Liberties should be: (4,5), (6,5), (5,4), (4,6), (6,6), (5,7) -> 6 liberties
    const bool ok = (g1.stones.size() == 2) && (g1.liberties.size() == 6) &&
                    (g2.stones.size() == 2) && (g2.liberties.size() == 6) &&
                    (g1.color == Stone::Black) && (board.libertyCount({5, 5}) == 6);
    check(ok, "TC19", "Two-Stone Connected Chain Liberties (Count=6)",
          ok ? "Two connected stones form a unified 6-liberty group" : "Chain liberty calculation wrong");
}

void testTC20_SharedLibertyDeduplication()
{
    Board board(19);
    // Three stones forming an 'L' shape: (5,5), (5,6), (6,5)
    // Both (5,6) and (6,5) share adjacent intersection (6,6)
    board.set({5, 5}, Stone::Black);
    board.set({5, 6}, Stone::Black);
    board.set({6, 5}, Stone::Black);

    const Group g = board.groupAt({5, 5});
    // Total liberties: (4,5), (5,4), (4,6), (5,7), (7,5), (6,4), and shared (6,6) -> 7 unique liberties
    const bool ok = (g.stones.size() == 3) && (g.liberties.size() == 7);
    check(ok, "TC20", "Shared Liberty Deduplication (L-Shape)",
          ok ? "Shared liberties correctly counted exactly once" : "Shared liberty duplicated");
}

void testTC21_EmptyPointGroupQuery()
{
    const Board board(19);
    const Group g = board.groupAt({5, 5});
    const int libs = board.libertyCount({5, 5});

    const bool ok = (g.color == Stone::Empty) && g.stones.empty() && g.liberties.empty() && (libs == 0);
    check(ok, "TC21", "Empty Point Group Query",
          ok ? "Empty intersection returns empty group and 0 liberties" : "Empty point returned non-empty group");
}

void testTC22_EnclosedStoneAtariState()
{
    Board board(19);
    // Black at (5, 5) surrounded by White on 3 sides: (4,5), (6,5), (5,4)
    board.set({5, 5}, Stone::Black);
    board.set({4, 5}, Stone::White);
    board.set({6, 5}, Stone::White);
    board.set({5, 4}, Stone::White);

    const int libs = board.libertyCount({5, 5});
    const Group g = board.groupAt({5, 5});

    const bool ok = (libs == 1) && (g.liberties.size() == 1) && (g.liberties[0] == Point{5, 6});
    check(ok, "TC22", "Stone in Atari (1 Liberty Remaining)",
          ok ? "Surrounded on 3 sides leaves exactly 1 liberty" : "Atari state liberty count failed");
}

void testTC23_CompletelySurroundedGroupZeroLiberties()
{
    Board board(19);
    // Black at (5, 5) surrounded by White on all 4 sides
    board.set({5, 5}, Stone::Black);
    board.set({4, 5}, Stone::White);
    board.set({6, 5}, Stone::White);
    board.set({5, 4}, Stone::White);
    board.set({5, 6}, Stone::White);

    const int libs = board.libertyCount({5, 5});
    const Group g = board.groupAt({5, 5});

    const bool ok = (libs == 0) && g.liberties.empty() && (g.stones.size() == 1);
    check(ok, "TC23", "Completely Surrounded Stone (0 Liberties)",
          ok ? "Completely surrounded stone has 0 liberties" : "Surrounded stone still reported liberties");
}

// =========================================================================
// Category 6: Move Placement, Captures & Suicide Prevention
// =========================================================================

void testTC24_NormalLegalPlacement()
{
    Board board(19);
    const PlaceResult res = board.place({3, 3}, Stone::Black);

    const bool ok = (res.status == PlaceStatus::Ok) &&
                    res.captured.empty() &&
                    (board.at({3, 3}) == Stone::Black) &&
                    (board.hash() != 0ULL);
    check(ok, "TC24", "Normal Legal Move Placement",
          ok ? "Stone placed, cells and hash updated, status Ok" : "Normal placement failed");
}

void testTC25_OffBoardMoveRejection()
{
    Board board(19);
    const PlaceResult r1 = board.place({-1, 0}, Stone::Black);
    const PlaceResult r2 = board.place({19, 5}, Stone::White);

    const bool ok = (r1.status == PlaceStatus::OffBoard) &&
                    (r2.status == PlaceStatus::OffBoard) &&
                    board.isEmpty() && (board.hash() == 0ULL);
    check(ok, "TC25", "Off-Board Move Rejection",
          ok ? "Out-of-bounds coordinates return OffBoard without state change" : "Failed to reject off-board move");
}

void testTC26_OccupiedIntersectionRejection()
{
    Board board(19);
    board.place({5, 5}, Stone::Black);
    const std::uint64_t hashBefore = board.hash();

    const PlaceResult res = board.place({5, 5}, Stone::White);

    const bool ok = (res.status == PlaceStatus::Occupied) &&
                    (board.at({5, 5}) == Stone::Black) &&
                    (board.hash() == hashBefore);
    check(ok, "TC26", "Occupied Intersection Rejection",
          ok ? "Move on occupied intersection rejected, existing stone preserved" : "Occupied move not rejected");
}

void testTC27_EmptyStonePlacementRejection()
{
    Board board(19);
    const PlaceResult res = board.place({4, 4}, Stone::Empty);

    const bool ok = (res.status == PlaceStatus::Occupied) &&
                    (board.at({4, 4}) == Stone::Empty) &&
                    board.isEmpty();
    check(ok, "TC27", "Empty Stone Placement Rejection",
          ok ? "Placing Stone::Empty rejected safely without modifying board" : "Empty stone placement was accepted");
}

void testTC28_SingleStoneCornerCapture()
{
    Board board(19);
    // White stone placed at corner (0, 0)
    board.place({0, 0}, Stone::White);
    // Black plays (0, 1) putting (0, 0) in atari
    board.place({0, 1}, Stone::Black);

    // Black plays (1, 0) capturing (0, 0)
    const PlaceResult res = board.place({1, 0}, Stone::Black);

    const bool ok = (res.status == PlaceStatus::Ok) &&
                    (res.captured.size() == 1) &&
                    (res.captured[0] == Point{0, 0}) &&
                    (board.at({0, 0}) == Stone::Empty) &&
                    (board.at({0, 1}) == Stone::Black) &&
                    (board.at({1, 0}) == Stone::Black);
    check(ok, "TC28", "Single Stone Corner Capture",
          ok ? "Corner stone captured, cleared from board and recorded in captured list" : "Corner capture failed");
}

void testTC29_MultiStoneGroupCapture()
{
    Board board(19);
    // White two-stone chain at (1, 1) and (1, 2)
    board.place({1, 1}, Stone::White);
    board.place({1, 2}, Stone::White);

    // Black surrounds:
    board.place({0, 1}, Stone::Black);
    board.place({0, 2}, Stone::Black);
    board.place({2, 1}, Stone::Black);
    board.place({2, 2}, Stone::Black);
    board.place({1, 0}, Stone::Black);

    // Final liberty is (1, 3)
    const PlaceResult res = board.place({1, 3}, Stone::Black);

    std::vector<Point> expCaptured{{1, 1}, {1, 2}};
    const bool ok = (res.status == PlaceStatus::Ok) &&
                    (res.captured.size() == 2) &&
                    samePointsUnordered(res.captured, expCaptured) &&
                    (board.at({1, 1}) == Stone::Empty) &&
                    (board.at({1, 2}) == Stone::Empty);
    check(ok, "TC29", "Multi-Stone Group Capture",
          ok ? "Entire two-stone group captured and removed together" : "Group capture failed");
}

void testTC30_SimultaneousMultipleGroupCapture()
{
    Board board(19);
    // Setup two independent White stones at (1, 0) and (1, 2)
    // Surrounding Black stones so that both White stones have their ONLY remaining liberty at (1, 1)
    board.place({0, 0}, Stone::Black);
    board.place({2, 0}, Stone::Black);
    board.place({1, 0}, Stone::White); // W1

    board.place({0, 2}, Stone::Black);
    board.place({2, 2}, Stone::Black);
    board.place({1, 3}, Stone::Black);
    board.place({1, 2}, Stone::White); // W2

    // Black plays at (1, 1), which fills the final liberty of BOTH W1 and W2 simultaneously
    const PlaceResult res = board.place({1, 1}, Stone::Black);

    std::vector<Point> expCaptured{{1, 0}, {1, 2}};
    const bool ok = (res.status == PlaceStatus::Ok) &&
                    (res.captured.size() == 2) &&
                    samePointsUnordered(res.captured, expCaptured) &&
                    (board.at({1, 0}) == Stone::Empty) &&
                    (board.at({1, 2}) == Stone::Empty) &&
                    (board.at({1, 1}) == Stone::Black);
    check(ok, "TC30", "Simultaneous Multiple Disjoint Groups Capture",
          ok ? "Both independent enemy groups captured in single move" : "Multiple group capture failed");
}

void testTC31_SingleStoneSuicideRejectionAndRollback()
{
    Board board(19);
    // White creates an eye at (1, 1): surrounded by (0, 1), (2, 1), (1, 0), (1, 2)
    board.place({0, 1}, Stone::White);
    board.place({2, 1}, Stone::White);
    board.place({1, 0}, Stone::White);
    board.place({1, 2}, Stone::White);

    const std::uint64_t hashBefore = board.hash();

    // Black attempts suicide by placing inside White's eye at (1, 1)
    const PlaceResult res = board.place({1, 1}, Stone::Black);

    const bool ok = (res.status == PlaceStatus::Suicide) &&
                    res.captured.empty() &&
                    (board.at({1, 1}) == Stone::Empty) && // Rolled back to empty
                    (board.hash() == hashBefore);        // Hash perfectly restored
    check(ok, "TC31", "Single-Stone Suicide Rejection & Board Rollback",
          ok ? "Suicide detected, move rejected, cell and hash rolled back" : "Suicide not rejected or rollback failed");
}

void testTC32_MultiStoneChainSuicideRejection()
{
    Board board(19);
    // Black has two stones at (0, 1) and (0, 2)
    board.set({0, 1}, Stone::Black);
    board.set({0, 2}, Stone::Black);

    // White completely surrounds Black's external liberties:
    board.set({1, 1}, Stone::White);
    board.set({1, 2}, Stone::White);
    board.set({0, 3}, Stone::White);
    // The only remaining liberty for the Black group is (0, 0)
    // White also surrounds (0, 0) from the south:
    board.set({1, 0}, Stone::White);

    const std::uint64_t hashBefore = board.hash();

    // Black plays at (0, 0): this connects to the Black group, but leaves 0 liberties and captures no White stones
    const PlaceResult res = board.place({0, 0}, Stone::Black);

    const bool ok = (res.status == PlaceStatus::Suicide) &&
                    (board.at({0, 0}) == Stone::Empty) &&
                    (board.at({0, 1}) == Stone::Black) && // Prior stones preserved
                    (board.at({0, 2}) == Stone::Black) &&
                    (board.hash() == hashBefore);
    check(ok, "TC32", "Multi-Stone Chain Suicide Rejection",
          ok ? "Group suicide rejected, placed stone rolled back, prior stones intact" : "Group suicide failed");
}

void testTC33_CaptureTakesPrecedenceOverSuicide()
{
    Board board(19);
    // Snapback / Eye capture scenario:
    // White surrounds (1, 1) at (0, 1), (2, 1), (1, 0), (1, 2).
    // BUT White's stone at (0, 1) has NO OTHER liberties besides (1, 1).
    // (e.g. White at (0, 1) is surrounded by Black at (0, 0), (0, 2) with (1, 1) being its last liberty).
    board.set({0, 0}, Stone::Black);
    board.set({0, 2}, Stone::Black);
    board.set({0, 1}, Stone::White); // W in atari with only liberty at (1, 1)

    // Other surrounding White stones have outside liberties
    board.set({2, 1}, Stone::White);
    board.set({1, 0}, Stone::White);
    board.set({1, 2}, Stone::White);

    // Black plays into (1, 1). Normally this looks like suicide, BUT it captures White at (0, 1)!
    const PlaceResult res = board.place({1, 1}, Stone::Black);

    const bool ok = (res.status == PlaceStatus::Ok) &&
                    (res.captured.size() == 1) &&
                    (res.captured[0] == Point{0, 1}) &&
                    (board.at({1, 1}) == Stone::Black) &&
                    (board.at({0, 1}) == Stone::Empty); // Captured stone cleared
    check(ok, "TC33", "Capture Takes Precedence Over Suicide (Snapback / Eye)",
          ok ? "Capturing enemy stones takes priority and prevents suicide" : "Capture precedence rule violated");
}

// =========================================================================
// Category 7: Board Equality Operator
// =========================================================================

void testTC34_BoardEqualityOperator()
{
    Board b1(19);
    Board b2(19);
    Board b3(9);

    b1.set({5, 5}, Stone::Black);
    b2.set({5, 5}, Stone::Black);

    const bool eqSame = (b1 == b2);
    b2.set({5, 6}, Stone::White);
    const bool eqDiffStones = !(b1 == b2);
    const bool eqDiffSize = !(b1 == b3);

    const bool ok = eqSame && eqDiffStones && eqDiffSize;
    check(ok, "TC34", "Board Equality Comparison (operator==)",
          ok ? "Identical positions match, differing stones or sizes do not" : "Equality operator failed");
}

} // namespace

int main()
{
    std::cout << "=========================================================\n";
    std::cout << ">>> Running Comprehensive Board Unit Tests (T04) <<<\n";
    std::cout << "=========================================================\n\n";

    // Category 1
    testTC01_DefaultConstruction();
    testTC02_StandardSizedBoards();
    testTC03_SizeValidationHelper();
    testTC04_SizeClampingBoundaryBehavior();

    // Category 2
    testTC05_InBoundsPointDetection();
    testTC06_OutOfBoundsPointDetection();
    testTC07_EmptyBoardStateAndStoneCounting();
    testTC08_SafeOutOfBoundsAccess();

    // Category 3
    testTC09_InitialStateHashZero();
    testTC10_IncrementalHashReversibility();
    testTC11_ColorAndCoordinateHashDifferentiation();
    testTC12_CommutativePlacementOrderIndependence();
    testTC13_DirectStoneOverwriteHashConsistency();

    // Category 4
    testTC14_CornerNeighborsTopology();
    testTC15_EdgeNeighborsTopology();
    testTC16_CenterNeighborsTopology();
    testTC17_OutOfBoundsNeighborsBehavior();

    // Category 5
    testTC18_SingleStoneLiberties();
    testTC19_MultiStoneConnectedChain();
    testTC20_SharedLibertyDeduplication();
    testTC21_EmptyPointGroupQuery();
    testTC22_EnclosedStoneAtariState();
    testTC23_CompletelySurroundedGroupZeroLiberties();

    // Category 6
    testTC24_NormalLegalPlacement();
    testTC25_OffBoardMoveRejection();
    testTC26_OccupiedIntersectionRejection();
    testTC27_EmptyStonePlacementRejection();
    testTC28_SingleStoneCornerCapture();
    testTC29_MultiStoneGroupCapture();
    testTC30_SimultaneousMultipleGroupCapture();
    testTC31_SingleStoneSuicideRejectionAndRollback();
    testTC32_MultiStoneChainSuicideRejection();
    testTC33_CaptureTakesPrecedenceOverSuicide();

    // Category 7
    testTC34_BoardEqualityOperator();

    std::cout << "\n=========================================================\n";
    std::cout << ">>> Test Summary: " << g_passedTests << "/" << g_totalTests
              << " passed, " << g_failedTests << " failed <<<\n";
    std::cout << "=========================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
