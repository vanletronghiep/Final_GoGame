#include "Game.h"

// Game Difficulty
std::string difficultyName(Difficulty difficulty)
{
    switch (difficulty)
    {
    case Difficulty::Easy:
        return "Easy";
    case Difficulty::Medium:
        return "Medium";
    case Difficulty::Hard:
        return "Hard";
    }
    return "Unknown";
}

// Constructor of Game class - receiving config as configuration
Game::Game(GameConfig config)
    : config_(config) // member initializer List
    , current_(freshState()) // generate current state by calling freshState()
{}

// freshState - Function to initialize new game state.
Game::State Game::freshState() const
{
    // game current position -> vector of taken moves -> current phase -> vector of dead stones
    State state{Position(config_.boardSize), {}, Phase::Playing, {}};
    // Create a initial vector of deadstones, val = false
    state.deadStones.assign(static_cast<std::size_t>(state.position.board().area()), false);
    return state;
}

// Determine AI Color
Stone Game::aiColor() const
{
    return isAIGame() ? opponent(config_.humanColor) : Stone::Empty;
}

// is AI Turn
bool Game::isAITurn() const
{
    return (isAIGame() && phase() == Phase::Playing && toMove() == aiColor());
}

std::string Game::playerLabel(Stone stone) const
{
    const std::string color = stoneName(stone);
    if (!isAIGame()) // Player1(Black) or Player2(White)
    {
        return (stone == Stone::Black ? "Player 1 (" : "Player 2 (") + color + ")";
    }
    // AI Game
    if (stone == config_.humanColor)
    {
        return "You (" + color + ")";
    }
    else
    {
        return "AI " + difficultyName(config_.difficulty) + " (" + color + ")";
    }
}

MoveReport Game::play(const Move& move)
{
    MoveReport report;
    report.player = toMove(); // which color takes this turn
    report.move = move;       // save move
    // Phase != Playing -> Scoring/Finished
    if (phase() != Phase::Playing)
    {
        report.error = MoveError::GameNotInProgress;
        return report;
    }

    State next = current_;
    MoveOutcome outcome = next.position.play(move);
    // next = clone current_ state -> using for trial move
    if (!outcome.ok()) // if trial move is error
    {
        report.error = outcome.error; // save error to report
        return report;
    }
    // valid trial move -> record
    next.moves.push_back(move);
    // Consecutive Passes >= 2
    if (next.position.consecutivePasses() >= 2) // scoring
    {
        next.phase = Phase::Scoring;
        next.deadStones.assign(next.deadStones.size(), false); // reset deadstones bool array
        report.enteredScoring = true;  // flag for UI, entered Scoring Phase
    }
    // undo Stack - savings all move
    undoStack_.push_back(std::move(current_));
    current_ = std::move(next); // transfer ownership
    redoStack_.clear();         // clear redo stack - no redo move
    report.captured = std::move(outcome.captured); // transfer ownership
    return report;
}

// Game reset
void Game::reset()
{
    current_ = freshState();
    undoStack_.clear();
    redoStack_.clear();
}

bool Game::canUndo() const
{
    return !undoStack_.empty() && phase() != Phase::Finished;
}

bool Game::canRedo() const
{
    return !redoStack_.empty() && phase() != Phase::Finished;
}

bool Game::undo()
{
    if (!canUndo())
    {
        return false;
    }
    // push the redo to the stack
    redoStack_.push_back(std::move(current_));
    current_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    return true;
}

bool Game::redo()
{
    if (!canRedo())
    {
        return false;
    }

    undoStack_.push_back(std::move(current_));
    current_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    return true;
}

int Game::undoTurn()
{
    // P - Undo, then AI has to undo too -> if possible to undo
    // While loop usually take 2 undo - 1 for player and 1 for AI
    if (!isAIGame())
    {
        return undo() ? 1 : 0;
    }
    int steps = 0;
    while (undo())
    {
        steps++;
        if (toMove() == config_.humanColor)
        {
            break;
        }
    }
    // HANDLING EDGE CASE
    // Edge case: Suppose PvAI mode
    // - AI go first
    // - User click UNDO
    // - Delete AI Move
    // - step = 1
    // - toMove() = Black -> No break
    // - undo() = false (empty()) => break loop
    // - It is not your turn, it is AI turn => Therefore, no undo move for this
    // case => Auto Redo for this case
    if (steps > 0 && toMove() != config_.humanColor)
    {
        for (int i = 0; i < steps; ++i)
        {
            redo();
        }
        return 0;
    }
    return steps; // STEP never > 2
}

int Game::redoTurn()
{
    if (!isAIGame())
    {
        return redo() ? 1 : 0;
    }
    int steps = 0;
    while (redo())
    {
        steps++;
        if (toMove() == config_.humanColor || phase() != Phase::Playing)
        {
            break;
        }
    }
    return steps;
}

// For UI display && analyzing games
std::vector<Move> Game::redoMoves() const
{
    std::vector<Move> result;
    for (auto state = redoStack_.rbegin(); state != redoStack_.rend(); ++state)
    {
        // state - pointer of redoStack_
        //  vector<State> redoStack_;
        //  State - ... moves -> vector of moves before
        if (!state->moves.empty())
        {
            result.push_back(state->moves.back());
        }
    }
    return result;
}

// toggle phase - reversing g - explain later in working_session.md
bool Game::toggleDeadGroup(Point point)
{
    if (phase() != Phase::Scoring || board().at(point) == Stone::Empty)
    {
        return false;
    }
    // call BFS/Flood Fill to find allies
    const Group group = board().groupAt(point);
    // new state
    const bool markDead = !current_.deadStones[deadIndex(point)];
    // new state for group of stones
    for (const Point& stone : group.stones) current_.deadStones[deadIndex(stone)] = markDead;
    
    return true;
}

// deadIndex (2D -> 1D)

//  point is dead
bool Game::isDead(Point point) const
{
    return board().contains(point) && current_.deadStones[deadIndex(point)];
}


ScoreBreakdown Game::score() const
{
    return scoreByArea(board(), current_.deadStones, config_.komi);
}

// resume Play - cancel scoring phase
bool Game::resumePlay()
{
    if (phase() != Phase::Scoring) return false;
    // Scoring phase -> Reset all when player decide resume
    current_.phase = Phase::Playing;
    current_.position.clearPasses();
    current_.deadStones.assign(current_.deadStones.size(), false);
    redoStack_.clear();
    return true;
}

bool Game::acceptScore()
{
    if (phase() != Phase::Scoring) return false;
    current_.phase = Phase::Finished;
    redoStack_.clear();
    return true;
}
