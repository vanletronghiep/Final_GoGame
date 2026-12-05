#pragma once

#include <string>
#include <cstdint>
#include <optional>

//===================
// 1. STONE
//===================

enum class Stone : std::uint8_t {
    Empty = 0,
    Black = 1,
    White = 2
};


// Return the opponent stone
Stone opponent(Stone stone);
// Return the name of the stone
std::string stoneName(Stone stone);

//===================
// 2. POINT
//===================

struct Point {
    int row = 0;
    int col = 0;

    friend bool operator==(const Point&, const Point&) = default;
};

//====
// 3. MOVE
//====

enum class MoveType { Place, Pass };

struct Move {
    MoveType type = MoveType::Pass;
    Point point;

    static Move place(Point point);
    static Move pass();
    bool isPass() const;

    friend bool operator==(const Move&, const Move&) = default;
};

//====================
// 4. CONVERSION
//====================

std::string toGoCoordinate(Point point, int boardSize);
//Convert Coordinate from (row, col) to Go Coordinate (A1, B2, etc.)

std::optional<Point> parseGoCoordinate(const std::string& text, int boardSize);
//Convert Coordinate from Go Coordinate (A1, B2, etc.) to (row, col)

std::string moveToText(const Move& move, int boardSize);
//Convert Move from (row, col) to Go Coordinate (A1, B2, etc.)

std::optional<Move> parseMoveText(const std::string& text, int boardSize);
//Convert Move from Go Coordinate (A1, B2, etc.) to (row, col)



//