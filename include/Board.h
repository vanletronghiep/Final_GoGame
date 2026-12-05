#pragma once

#include "Types.h"

#include <array>
#include <cstdint>
#include <vector>

struct Neighbors {
    // Save neighbors points (maximium 4 points, there are case with 2, 3 neighbors points)
    std::array<Point, 4> points{};
    // number of neighbors
    int count = 0;
    // begin() point in the array, end() = begin() + count
    const Point* begin() const { return points.data(); }
    const Point* end() const { return points.data() + count; }
};

struct Group {
    // color of the stone, default = empty
    Stone color = Stone::Empty;
    // list of same color stones, adjacent in horizontal or vertical
    std::vector<Point> stones;
    // List of free cell that is adjacent
    std::vector<Point> liberties;
    // following the rules, if liberties.empty() == true => enemy stones -> eliminated
};

// 4 case of making a move
enum class PlaceStatus { Ok, OffBoard, Occupied, Suicide };

struct PlaceResult {
    PlaceStatus status = PlaceStatus::Ok;
    // list of captured stones
    std::vector<Point> captured;
};

class Board {
public:
    // default size = 19
    static constexpr int maxSize = 19;
    explicit Board(int size = maxSize);
    //size
    int size() const { return size_; }
    // number of intersections
    int area() const { return size_ * size_; }
    // check if point is in the board
    bool contains(Point point) const;
    // get color 
    Stone at(Point point) const;
    // we use Zobrist hashing, therefore we have use this function to assign and update hash value
    void set(Point point, Stone stone);
    // return hash value of the board that state
    std::uint64_t hash() const { return hash_; }
    // count number of black/white stones on the board
    int stoneCount(Stone stone) const;
    // no black/white stone
    bool isEmpty() const;
    //neighbors
    Neighbors neighbors(Point point) const;
    //adjacent stones or free cell
    Group groupAt(Point point) const;
    // count number of liberties
    int libertyCount(Point point) const;
    // making a move, valid, outside playzone, suicide
    PlaceResult place(Point point, Stone stone);
    // define operator to compare two boards
    friend bool operator==(const Board& left, const Board& right);

private:
    // convert 2D coordinate to 1D
    int index(Point point) const { return point.row * size_ + point.col; }

    int size_;
    std::vector<Stone> cells_;
    std::uint64_t hash_ = 0;
};

bool isValidBoardSize(int size);
