#pragma once
// AI-assisted: see QAI23 and QAI25

#include <atomic>
#include <future>
#include <memory>
#include <optional>
#include "Types.h"   // Move, Point, Stone, MoveError
#include "Position.h"

enum class AIDifficulty {
    Easy,
    Medium,
    Hard
};

// Cooperative stop: shared flag the GUI (T22) can hold as
// std::shared_ptr<std::atomic<bool>>; Hard polls it every expanded node,
// Medium every root move and reply.
using StopFlag = std::shared_ptr<std::atomic<bool>>;

// Chooses a legal move for pos.toMove().
//   - Easy:   uniformly random legal placement (std::mt19937)
//   - Medium: full-width minimax depth 2 with alpha-beta cuts, polls stopFlag
//   - Hard:   alpha-beta depth 4 over top-16 candidates, ~2.5s budget,
//             polls stopFlag; falls back to best-so-far / legal / pass.
// No tier fills its own eyes. The AI passes when only own eyes remain, or
// when the opponent just passed and the AI leads on area score (komi used).
// Never throws; the returned Move is always legal for pos.toMove().
Move chooseAIMove(const Position& pos, AIDifficulty difficulty,
                 StopFlag stopFlag = nullptr, double komi = 7.5);

// Asynchronous wrapper around chooseAIMove. One object per AI seat;
// all methods are called from the same (game-loop / UI) thread.
// The search runs on a background thread; takeDecision() polls it
// without blocking; cancel() flips the atomic stop flag and returns
// immediately (<= 50 ms; the worker stops at its next poll point).
class AIPlayer {
public:
    AIPlayer();
    ~AIPlayer();               // cancels any in-flight search; waits at most one poll interval
    AIPlayer(const AIPlayer&) = delete;
    AIPlayer& operator=(const AIPlayer&) = delete;

    // Dispatch a fresh search for pos.toMove() on a background thread.
    // If a search is in flight, it is cancelled and replaced.
    // The lambda copies pos, so the caller owns its Position afterwards.
    void requestMove(const Position& pos, AIDifficulty diff, double komi = 7.5);

    // Non-blocking poll: the move if the search already finished,
    // std::nullopt otherwise (search keeps running). The move is
    // consumed at most once.
    std::optional<Move> takeDecision();

    // Cooperative stop: *stopFlag_ = true; thinking_ = false.
    // Returns immediately; the worker exits at its next poll point.
    void cancel();

    // True while a search is in flight (between requestMove and the
    // successful takeDecision / a cancel).
    bool isThinking() const;

private:
    std::future<Move> pending_;  // valid() true only between requestMove and get()
    StopFlag stopFlag_;          // fresh per requestMove()
    bool thinking_ = false;      // caller-thread only
};

// --- Private helpers (declared in an anonymous namespace in AI.cpp) ---
// std::vector<Move> legalMoves(const Position& pos);
// std::vector<Move> topCandidates(const Position& pos, int n = 16);
// float  search(Position pos, int depth, float alpha, float beta,
//               Stone side, std::chrono::steady_clock::time_point deadline,
//               const StopFlag& stop);
// Move fallback(const Position& pos, const std::vector<Move>& legal);
