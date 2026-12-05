#pragma once
#include "Position.h"
#include "Scoring.h"
#include <string>
#include <vector>


// Hello world, before coding session, I will make an introduction.
// - Board -> Manage board net, neighbors, group, liberties.
// - Position -> Go Game Rule(Turn, Suicide Checking, Detecting Ko, Consecutive Pass, Hashing Value)
// - Scoring -> Calculate Game Score
// - Game - This working session -> Game Controller
//     + Game Configuration - Board Size, Mode, Game Level (PvAI Mode),...
//     + Game Phase: Playing - Scoring - Finished
//     + Undo/Redo
//     + ...

enum class GameMode { PlayerVsPlayer, PlayerVsAI };
enum class Difficulty { Easy, Medium, Hard };
enum class Phase { Playing, Scoring, Finished };
// Playing
// Scoring - Will be applied when there are 2 consecutive pass - Calculate score
// Finished - End Game -> Showing Game Score

std::string difficultyName(Difficulty difficulty);

// Game Configuration
struct GameConfig 
{ //default
    int boardSize = Board::maxSize;
    GameMode mode = GameMode::PlayerVsPlayer;
    Difficulty difficulty = Difficulty::Medium;
    Stone humanColor = Stone::Black;
    double komi = 7.5;
};

// Move Report
struct MoveReport 
{
    MoveError error = MoveError::None;
    Stone player = Stone::Empty;
    Move move;
    std::vector<Point> captured;
    bool enteredScoring = false;

    bool ok() const { return error == MoveError::None; }
};

class Game {
public:
    // Initialize a Game with certain Configuration
    explicit Game(GameConfig config = {});
    // Getters
    const GameConfig& config() const { return config_; }
    const Position& position() const { return current_.position; }
    const Board& board() const { return current_.position.board(); }
    Stone toMove() const { return current_.position.toMove(); } // Black or White to Move
    Phase phase() const { return current_.phase; } // Game Phase
    const std::vector<Move>& moves() const { return current_.moves; } // A list of completed move since the begining of the game.

    bool isAIGame() const { return config_.mode == GameMode::PlayerVsAI; } // AI Mode or not?
    Stone aiColor() const; // AI Color Stone
    bool isAITurn() const; // Is this turn for AI
    std::string playerLabel(Stone stone) const;

    MoveReport play(const Move& move); // Receive a move from Player/AI -> Checking valid -> Update Position -> Saving Undo history list.
    void reset();

    //able to undo or redo
    bool canUndo() const; 
    bool canRedo() const;
    // undo/redo
    bool undo();
    bool redo();
    //When Undo 2 consecutives times -> When playing with AI -> automatically undo/redo without undo/redo manually
    int undoTurn();
    int redoTurn();
    //Redo moves list
    std::vector<Move> redoMoves() const;

    // Some Group can be consider as Dead Stones without removing from board
    // When calculating tooi
    bool toggleDeadGroup(Point point); // swap state (Died <-> Alive) of a group. Explain in working_session.md about the rule.
    bool isDead(Point point) const;

    const std::vector<bool>& deadStones() const { return current_.deadStones; }

    ScoreBreakdown score() const;

    bool resumePlay();

    bool acceptScore();

private:
    struct State 
    {
        Position position; // Game current position(board, moves, consecutivepass, Ko)
        std::vector<Move> moves; //vector of moves before
        Phase phase = Phase::Playing; // current phase
        std::vector<bool> deadStones; // vector of dead stones
    };

    State freshState() const;
    int deadIndex(Point point) const { return point.row * board().size() + point.col; } //Convert Dead index from 2D to 1D

    GameConfig config_;
    State current_;
    std::vector<State> undoStack_;
    std::vector<State> redoStack_;
};
