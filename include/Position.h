#pragma once
#include "Board.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// A set of errors might occurs when player making a move
enum class MoveError { None, GameNotInProgress, OffBoard, Occupied, Suicide, Superko };

// Take the move error then produce a clear message for user
std::string describeMoveError(MoveError error);

//Making a move outcome
struct MoveOutcome {
    MoveError error = MoveError::None; // no error
    std::vector<Point> captured; // list of captured enemy pieces made after this move

    bool ok() const { return error == MoveError::None; }
};

class Position {
public:
    // constructor 
    explicit Position(int boardSize = Board::maxSize);

    const Board& board() const { return board_; }
    // which color is in the next move
    Stone toMove() const { return toMove_; }
    // number of captured pieces Black/White has captured
    int capturesBy(Stone stone) const;
    //number of pass, consecutivePasses == 2 - >stop the game
    int consecutivePasses() const { return consecutivePasses_; }
    // last move recorded, nullopt - no previous move (therefore std::optional)
    const std::optional<Move>& lastMove() const { return lastMove_; }
    // Return Zobrist hashing value - all board positions that have occurred throughout the game.
    const std::vector<std::uint64_t>& positionHistory() const { return positionHistory_; }
    // check for valid moves 
    MoveError checkMove(const Move& move) const;
    bool isLegal(const Move& move) const { return checkMove(move) == MoveError::None; }

    // Making Move
    MoveOutcome play(const Move& move);

    // clear pass
    void clearPasses() { consecutivePasses_ = 0; }

private:
    // Private funciton that experience placing a piece a Point -> temporary result & list of captured enemy pieces
    MoveError tryPlace(Point point, Board& result, std::vector<Point>& captured) const;
    // check if this board state is already existed
    bool repeatsEarlierPosition(std::uint64_t hash) const;

    //Initializing
    Board board_;
    //default first move = black
    Stone toMove_ = Stone::Black;
    std::array<int, 2> captures_{0, 0};
    int consecutivePasses_ = 0;
    std::optional<Move> lastMove_;
    std::vector<std::uint64_t> positionHistory_;
};