#include "Board.h"
#include <algorithm>

namespace
{
    //splitMix algorithm for hashing value
    std::uint64_t splitMix64(std::uint64_t value)
    {
        value += 0x9E3779B97F4A7C15ULL;
        value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
        value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
        return value ^ (value >> 31);
    }
    // Create ZobristKey
    std::uint64_t zobristKey(Point point, Stone stone)
    {
        if (stone == Stone::Empty) {
            return 0;
        }
        const auto cell = static_cast<std::uint64_t>(point.row * Board::maxSize + point.col);
        const auto color = stone == Stone::Black ? 1ULL : 2ULL;
        return splitMix64(cell * 4 + color);
    }
}

bool isValidBoardSize(int size)
{
    return size == 9 || size == 13 || size == 19;
}

Board::Board(int size)
    // clamp - constraint size [2:maxSize]
    : size_(std::clamp(size, 2, maxSize))
    // initialize 1D coordinate, every element is empty
    , cells_(static_cast<std::size_t>(size_ * size_), Stone::Empty)
{}

// Checking point is inside the board.
bool Board::contains(Point point) const
{
    return point.row >= 0 && point.row < size_ && point.col >= 0 && point.col < size_;
}

// Function: Taking Stone at Point
Stone Board::at(Point point) const
{
    return contains(point) ? cells_[index(point)] : Stone::Empty;
}

// Place a piece at Point, update hash state value of the board in O(1)
void Board::set(Point point, Stone stone)
{
    // checking if piece is out of the boundaries
    if (!contains(point)) {
        return;
    }
    Stone& cell = cells_[index(point)];
    // Remove preivous piece from hashing
    hash_ ^= zobristKey(point, cell);
    cell = stone;
    // Updating
    hash_ ^= zobristKey(point, cell);
}

//Count pieces of Black/White
int Board::stoneCount(Stone stone) const
{
    return static_cast<int>(std::count(cells_.begin(), cells_.end(), stone));
}

// checking if board is empty
bool Board::isEmpty() const
{
    return std::all_of(cells_.begin(), cells_.end(), [](Stone stone) { return stone == Stone::Empty; });
}

// Finding Valid Adjacent Intersections inside the board surrounding Point
Neighbors Board::neighbors(Point point) const
{
    Neighbors result;
    const std::array<Point, 4> candidates{{
        {point.row - 1, point.col},
        {point.row + 1, point.col},
        {point.row, point.col - 1},
        {point.row, point.col + 1},
    }};
    for (const Point& candidate : candidates) {
        if (contains(candidate)) {
            result.points[result.count++] = candidate;
        }
    }
    return result;
}
// Using BFS to find Group and Liberties
Group Board::groupAt(Point point) const
{
    Group group;
    group.color = at(point); //take color
    if (group.color == Stone::Empty) {
        return group;
    } //empty case

    //vst
    std::vector<char> visitedStone(cells_.size(), 0);
    std::vector<char> countedLiberty(cells_.size(), 0);
    std::vector<Point> frontier{point};
    visitedStone[index(point)] = 1;
    //BFS
    while (!frontier.empty()) {
        const Point current = frontier.back();
        frontier.pop_back();
        group.stones.push_back(current);
        for (const Point& next : neighbors(current)) {
            const Stone stone = at(next);
            if (stone == Stone::Empty) {
                if (!countedLiberty[index(next)]) {
                    countedLiberty[index(next)] = 1;
                    group.liberties.push_back(next);
                }
            } else if (stone == group.color && !visitedStone[index(next)]) {
                visitedStone[index(next)] = 1;
                frontier.push_back(next);
            }
        }
    }
    return group;
}

int Board::libertyCount(Point point) const
{
    return static_cast<int>(groupAt(point).liberties.size());
}

// Making move and Capturing
PlaceResult Board::place(Point point, Stone stone)
{
    // Inside Board Checking
    if (!contains(point)) {
        return {PlaceStatus::OffBoard, {}};
    }
    // Place a piece at an existed point - Occupied
    if (at(point) != Stone::Empty || stone == Stone::Empty) {
        return {PlaceStatus::Occupied, {}};
    }

    // Place piece, update cells_, hash_
    set(point, stone);
    PlaceResult result;
    // enemy stone
    const Stone enemy = opponent(stone);
    // Quick scan surrounding points, checking if it possible for capturing
    for (const Point& next : neighbors(point)) {
        // no enemy
        if (at(next) != enemy) {
            continue;
        }
        //enemygroup at neighbors
        Group enemyGroup = groupAt(next);
        if (!enemyGroup.liberties.empty()) {
            continue;
        }
        // liberties.empty() == true - Captured succesfully
        for (const Point& captured : enemyGroup.stones) {
            set(captured, Stone::Empty); // remove enemy group
            result.captured.push_back(captured); // save enemy coordinates being captured
        }
    }
    // Notify Suicide
    // If we don't capture any enemy piece, and our group of piece's libertycount = 0 -> suicide
    if (result.captured.empty() && libertyCount(point) == 0) {
        set(point, Stone::Empty);
        return {PlaceStatus::Suicide, {}};
    }
    return result;
}
// compare 2 boards
bool operator==(const Board& left, const Board& right)
{
    return left.size_ == right.size_ && left.cells_ == right.cells_;
}
