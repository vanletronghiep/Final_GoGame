#include "Position.h"
#include <algorithm>


//message for user
std::string describeMoveError(MoveError error)
{
    switch (error) {
    case MoveError::None:
        return "Move accepted";
    case MoveError::GameNotInProgress:
        return "The game is not in progress";
    case MoveError::OffBoard:
        return "That point is outside the board";
    case MoveError::Occupied:
        return "That intersection is already occupied";
    case MoveError::Suicide:
        return "Suicide is not allowed: the stone would have no liberties";
    case MoveError::Superko:
        return "Ko rule violation: cannot repeat board state. Play a Ko threat elsewhere first!";
    }
    return "Unknown error";
}


Position::Position(int boardSize)
    : board_(boardSize) // board size
    , positionHistory_{board_.hash()} //initialize board state hashing value
{}


//return the number of captured pieces by Black/White Stone
int Position::capturesBy(Stone stone) const
{
    if (stone == Stone::Black) {
        return captures_[0];
    }
    if (stone == Stone::White) {
        return captures_[1];
    }
    return 0;
}

// Dry run validation
MoveError Position::checkMove(const Move& move) const
{
    // TestCase 25 - Failed - Adding more edge cases
    if (consecutivePasses_ >= 2) {
        return MoveError::GameNotInProgress;
    }
    //Pass - Valid Move - MoveError = None
    if (move.isPass()) {
        return MoveError::None;
    }
    // Create a scratch board - a temporary copy version board
    Board scratch = board_;
    // Scratch captured vector
    std::vector<Point> captured;
    // try place
    return tryPlace(move.point, scratch, captured);
}

// Game Coordination - Making a Move, Place a Piece, Taking turns, update captured pieces array, Board state history
MoveOutcome Position::play(const Move& move)
{
    MoveOutcome outcome;
    // Same rule as checkMove(): two consecutive passes end the game,
    // so a terminal Position refuses every further move.
    if (consecutivePasses_ >= 2)
    {
        outcome.error = MoveError::GameNotInProgress;
        return outcome;
    }
    if (move.isPass()) 
    {
        ++consecutivePasses_;
    } // No Pass
    else 
    {   // In this case, player will make a move
        // To prevent Suicide or Superko, we create new version of board_, if MoveError happens, there still a backup version (original board_)
        Board next = board_;
        //Try to make a move on next, save captured pieces
        outcome.error = tryPlace(move.point, next, outcome.captured);
        // Move Error Detected - OffBoard, Occupied, Suicide, Superko
        if (!outcome.ok()) {
            outcome.captured.clear(); // clear captured pieces
            return outcome;
        }
        // Swap pointer - O(1) approach
        board_ = std::move(next);
        // update total capture pieces
        captures_[toMove_ == Stone::Black ? 0 : 1] += static_cast<int>(outcome.captured.size());
        // board history
        positionHistory_.push_back(board_.hash());
        consecutivePasses_ = 0;
    }
    lastMove_ = move;
    toMove_ = opponent(toMove_);
    return outcome;
}
// tryplace function
MoveError Position::tryPlace(Point point, Board& result, std::vector<Point>& captured) const
{
    //From PlaceStatus to MoveError (System)
    PlaceResult placement = result.place(point, toMove_);
    switch (placement.status) {
    case PlaceStatus::OffBoard:
        return MoveError::OffBoard;
    case PlaceStatus::Occupied:
        return MoveError::Occupied;
    case PlaceStatus::Suicide:
        return MoveError::Suicide;
    case PlaceStatus::Ok:
        break;
    }
    if (repeatsEarlierPosition(result.hash())) {
        return MoveError::Superko;
    }
    captured = std::move(placement.captured);
    // Compile Error when running test.file - No return
    return MoveError::None;
}

// Repeat Earlier Position - Zobrist hash value repeats
// bool Position::repeatsEarlierPosition(std::uint64_t hash) const
// {
//     return std::find(positionHistory_.begin(), positionHistory_.end(), hash) != positionHistory_.end();
// }
bool Position::repeatsEarlierPosition(std::uint64_t hash) const
{
    return std::find(positionHistory_.begin(), positionHistory_.end(), hash) != positionHistory_.end();
}