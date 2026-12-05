// AI-assisted: see QAI23 and QAI25
// T12 — AI difficulty tiers (Easy / Medium / Hard) for go::gocore.
// Headless by invariant §1.1: standard library only, no SFML/OpenGL.
#include "AI.h"
#include "Evaluator.h"   // go::evaluatePosition
#include "Scoring.h"     // scoreByArea (pass decision)

#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <vector>

namespace {

    constexpr int kHardDepth = 4;
    constexpr int kCandidates = 16;
    constexpr std::chrono::milliseconds kHardBudget{2500};

    const float kNegInf = -std::numeric_limits<float>::infinity();
    const float kPosInf = std::numeric_limits<float>::infinity();

    //---- §4.3 — Legal-move enumeration -------------------------------------
    // Row-major sweep over every cell; keep a point iff an empty placement
    // there is legal for pos.toMove() (isLegal covers occupied points,
    // suicide and the positional-superko history). Row-major order is
    // load-bearing for determinism (§1.4): every later tie-break relies on
    // this fixed order rather than a random one.
    // A point whose every neighbour is one of `me`'s stones is `me`'s own
    // eye. Filling it never helps (it cannot capture anything) and destroys
    // the liberties that keep the group alive, so no tier ever plays there
    // (F01). This is the simple orthogonal test; false eyes are not detected.
    bool isOwnEye(const Board& board, Point p, Stone me) {
        for (const Point& n : board.neighbors(p)) {
            if (board.at(n) != me) {
                return false;
            }
        }
        return true;
    }

    std::vector<Move> legalMoves(const Position& pos) {
        const Board& board = pos.board();
        std::vector<Move> legal;
        int size = board.size();
        for (int row = 0; row < size; ++row) {
            for (int col = 0; col < size; ++col) {
                Point p{row, col};
                if (board.at(p) == Stone::Empty && !isOwnEye(board, p, pos.toMove())) {
                    Move m = Move::place(p);
                    if (pos.isLegal(m)) {
                        legal.push_back(m);
                    }
                }
            }
        }
        return legal;
    }

    //---- §4.4 — Easy tier ---------------------------------------------------
    // One process-wide engine, seeded from std::random_device{}() on first
    // use, so Easy output is reproducible *within a run* (same engine state
    // ⇒ same pick sequence). No setAiSeed setter — seed control is out of
    // scope for T12; uniform pick over legal[].
    Move easyMove(const std::vector<Move>& legal) {
        static std::mt19937 engine{std::random_device{}()};
        std::uniform_int_distribution<int> pick(0, static_cast<int>(legal.size()) - 1);
        return legal[pick(engine)];
    }

    //---- §4.4b — Medium tier ------------------------------------------------
    // Minimax, depth 2, no RNG: the mover considers every legal placement;
    // under each, the opponent is assumed to pick the reply that MINIMIZES
    // the mover's score (zero-sum: the T11 evaluator is sign-antisymmetric,
    // evaluatePosition(p, opp(me)) == -evaluatePosition(p, me), so the
    // opponent's maximization is the mover's minimization). Leaves are
    // scored from the mover's own viewpoint; a mover with no available
    // reply by the opponent is simply evaluated on the child position.
    // Ties keep the first entry — legal[] is row-major (§4.3 determinism).
    Move mediumMove(const Position& pos, const std::vector<Move>& legal,
                    const StopFlag& stop) {
        const Stone me = pos.toMove();
        Move best = legal[0];
        float bestValue = std::numeric_limits<float>::lowest();
        std::optional<Move> preferredReply;
        for (const Move& m : legal) {
            // Cooperative stop (F13): poll at root moves and replies; an
            // interrupted root never replaces the best completed move.
            if (stop != nullptr && *stop) {
                break;
            }
            Position child = pos;    // value copy — caller's Position untouched
            child.play(m);
            auto replies = legalMoves(child);
            // Try the last strong reply first if it is still legal here.
            if (preferredReply) {
                const auto it = std::find(replies.begin(), replies.end(), *preferredReply);
                if (it != replies.end()) {
                    std::iter_swap(replies.begin(), it);
                }
            }
            // Score the child only when there is no eligible reply.
            float value = replies.empty() ? go::evaluatePosition(child, me) : kPosInf;
            std::optional<Move> worstReply;
            for (const Move& reply : replies) {
                if (stop != nullptr && *stop) {
                    return best;
                }
                Position grand = child;    // value copy
                grand.play(reply);
                const float score = go::evaluatePosition(grand, me);
                if (score < value) {
                    value = score;
                    worstReply = reply;
                }
                // The minimum can only decrease. Equality keeps the earlier root.
                if (value <= bestValue) {
                    preferredReply = worstReply;
                    break;
                }
            }
            if (value > bestValue) {
                bestValue = value;
                best = m;
                preferredReply = worstReply;
            }
        }
        return best;
    }

    //---- §4.5 — Hard tier candidate selection ---------------------------------
    // Why the buckets are capture (2000) > save-from-own-atari (1000) >
    // spread (minus the Manhattan distance to the nearest stone, plus a 0–2
    // edge bonus) —
    // required §7 comment: capture and survival mirror the urgency terms
    // go::evaluatePosition pays for (a capture swings the material term
    // (×1.0 per captured stone), reinforced by opponent-atari +10; saving
    // an own group in atari removes the own-atari penalty (−15 per group)
    // that would fire at the next leaf), so both sit above the heuristic
    // spread bucket. The spread score for an empty point at
    // distance d from its nearest stone is −d, plus the edge bonus
    // (minimum distance to any board edge, capped at 2 — 0/1/2), so points
    // near the fight rank first. The edge bonus breaks the empty-board
    // sentinel tie, so the top candidate on 19×19 is (2,2) — the
    // row-major-first point 2 lines in from both edges — instead of (0,0).
    // With stones present the distances are bounded, so the 2000/1000
    // tactical buckets still dominate.
    //
    // Implementation notes: capture/save are detected by a direct liberty
    // check on the neighbor groups (p captures iff some opponent neighbor
    // group has {p} as its single liberty; p saves iff some own neighbor
    // group does) — no scratch replay needed. The distance base is a
    // multi-source Manhattan BFS from all stones, computed once per call
    // (every cell keeps the sentinel value on a completely empty board).
    // Every candidate is filtered through pos.isLegal because the spread
    // scoring covers neither suicide nor superko. The list is sorted
    // (score desc, row-major asc) and truncated to n; on an empty board
    // that is the interior points 2 lines in from the edges, in row-major
    // order, and on real boards the points nearest the stones come first.
    std::vector<Move> topCandidates(const Position& pos, int n = 16) {
        const Board& board = pos.board();
        const int size = board.size();
        const int total = size * size;
        const Stone me = pos.toMove();
        const Stone opp = opponent(me);

        // Proximity base: 4-neighborhood Manhattan distance to the nearest
        // stone, one multi-source sweep per call so each empty cell below is
        // O(1).
        const int kFar = 1000 * 1000;
        std::vector<int> dist(total, kFar);
        int stoneCount = 0;
        {
            std::vector<int> queue;
            queue.reserve(total);
            for (int row = 0; row < size; ++row) {
                for (int col = 0; col < size; ++col) {
                    const int idx = row * size + col;
                    if (board.at({row, col}) != Stone::Empty) {
                        ++stoneCount;
                        dist[idx] = 0;
                        queue.push_back(idx);
                    }
                }
            }
            for (std::size_t head = 0; head < queue.size(); ++head) {
                const int idx = queue[head];
                const int r = idx / size;
                const int c = idx % size;
                const int d = dist[idx] + 1;
                if (r > 0 && d < dist[idx - size]) {
                    dist[idx - size] = d;
                    queue.push_back(idx - size);
                }
                if (r + 1 < size && d < dist[idx + size]) {
                    dist[idx + size] = d;
                    queue.push_back(idx + size);
                }
                if (c > 0 && d < dist[idx - 1]) {
                    dist[idx - 1] = d;
                    queue.push_back(idx - 1);
                }
                if (c + 1 < size && d < dist[idx + 1]) {
                    dist[idx + 1] = d;
                    queue.push_back(idx + 1);
                }
            }
        }

        // Single-liberty probe shared by the capture and save buckets.
        const auto soleLibertyIs = [&board](const Point& q, const Point& p) {
            const Group g = board.groupAt(q);
            return g.liberties.size() == 1 && g.liberties[0] == p;
        };

        struct Entry {
            int score = 0;
            int row = 0;
            int col = 0;
        };
        std::vector<Entry> scored;
        scored.reserve(total);
        for (int row = 0; row < size; ++row) {
            for (int col = 0; col < size; ++col) {
                const Point p{row, col};
                if (board.at(p) != Stone::Empty) {
                    continue;
                }
                const Move m = Move::place(p);
                if (isOwnEye(board, p, me) || !pos.isLegal(m)) {
                    continue;    // own eye / suicide / superko: never a candidate
                }
                const int edgeDist = std::min({row, col, size - 1 - row,
                                               size - 1 - col});
                // Spread bucket: near the fight (dist < 5) ranks above
                // far; the edge bonus (capped at 2) breaks the empty-board
                // sentinel tie toward the interior. See the §4.5 header
                // comment above.
                const int d = dist[row * size + col];
                const int spread = -d;
                int score = spread + std::min(edgeDist, 2);
                if (stoneCount > 0) {
                    const Neighbors nb = board.neighbors(p);
                    bool sawCapture = false;
                    for (const Point* it = nb.begin(); it != nb.end(); ++it) {
                        if (board.at(*it) == opp && soleLibertyIs(*it, p)) {
                            sawCapture = true;
                            break;
                        }
                    }
                    bool sawSave = false;
                    if (!sawCapture) {
                        for (const Point* it = nb.begin(); it != nb.end(); ++it) {
                            if (board.at(*it) == me && soleLibertyIs(*it, p)) {
                                sawSave = true;
                                break;
                            }
                        }
                    }
                    if (sawCapture) {
                        score = 2000;
                    } else if (sawSave) {
                        score = 1000;
                    }
                }
                scored.push_back(Entry{score, row, col});
            }
        }

        // (score desc, row-major asc), truncated to n.
        std::sort(scored.begin(), scored.end(),
                  [](const Entry& a, const Entry& b) {
                      if (a.score != b.score) return a.score > b.score;
                      if (a.row != b.row) return a.row < b.row;
                      return a.col < b.col;
                  });
        if (scored.size() > static_cast<std::size_t>(n)) {
            scored.resize(static_cast<std::size_t>(n));
        }
        std::vector<Move> out;
        out.reserve(scored.size());
        for (const Entry& e : scored) {
            out.push_back(Move::place(Point{e.row, e.col}));
        }
        return out;
    }

    //---- §4.6 — Hard tier: alpha-beta negamax over topCandidates ------------
    // Alpha-beta correctness (required §7 comment): this is textbook
    // alpha-beta negamax on one move tree. The game is zero-sum and the T11
    // evaluator is sign-antisymmetric (evaluatePosition(p, opponent(s)) ==
    // -evaluatePosition(p, s)), so maximizing "my" score at depth d is the
    // same question as the opponent maximizing "theirs" one ply deeper — under
    // the sign flip the maximizer's window (alpha, beta) simply mirrors
    // across zero at every recursion boundary, which is exactly what
    // `val = -search(pos, depth-1, -beta, -alpha, opp)` encodes. The cut
    // `alpha >= beta ⇒ break` is sound because it means an ancestor already
    // holds a move scoring at least beta, so nothing further in this subtree
    // can change that ancestor's choice. The §4.5 candidate ordering is what
    // makes the pruning *effective* rather than merely possible: candidates
    // are sorted best-first by the same weights the leaf evaluator pays, so
    // the first sibling searched is likely to set a strong alpha and the
    // remaining siblings then fail low and get pruned at depth >= 1 — that is
    // what keeps the depth-4 search inside the 2.5 s budget.
    float search(Position pos, int depth, float alpha, float beta, Stone side,
                 std::chrono::steady_clock::time_point deadline,
                 const StopFlag& stop) {
        // Cooperative stop (required §7 comment): stop/deadline are polled at
        // node entry only — a node is never interrupted mid-search, and the
        // abort propagates upward as a plain neutral return. chooseHard's
        // root loop breaks at the next poll and returns the best-so-far move
        // it already recorded, so the call never throws and, with the
        // fallback chain in chooseAIMove, never yields an illegal move.
        if ((stop != nullptr && *stop) || std::chrono::steady_clock::now() > deadline) {
            return 0.f;
        }
        if (depth == 0) {
            return go::evaluatePosition(pos, side);
        }
        const std::vector<Move> cands = topCandidates(pos, kCandidates);
        if (cands.empty()) {
            return go::evaluatePosition(pos, side);
        }
        float best = kNegInf;
        for (const Move& m : cands) {
            Position child = pos;    // per-iteration copy; the node's own
                                     // `pos` and every ancestor stay untouched
            child.play(m);
            const float val = -search(child, depth - 1, -beta, -alpha,
                                      opponent(side), deadline, stop);
            if (val > best) {
                best = val;
            }
            if (best > alpha) {
                alpha = best;
            }
            if (alpha >= beta) {
                break;            // prune: ancestor already has >= beta
            }
        }
        return best;
    }

    //---- §4.6 — Hard tier root ----------------------------------------------
    // The root loop is deliberately NOT the generic search(): it records the
    // best move as it goes, runs with an explicit (−inf, +inf) window, and
    // calls search() at depth 3 on each child. With that best-so-far state
    // the budget stop falls out naturally — the loop just stops and hands
    // back the best move seen so far (§4.6 note).
    Move chooseHard(const Position& pos, const std::vector<Move>& legal,
                    const StopFlag& stop,
                    std::chrono::steady_clock::time_point deadline) {
        const Stone them = opponent(pos.toMove());
        const std::vector<Move> candidates = topCandidates(pos, kCandidates);
        Move bestMove = legal[0];    // best-so-far starts as a known-legal move
        float bestValue = kNegInf;
        for (const Move& m : candidates) {
            Position child = pos;    // value copy — caller's Position untouched
            child.play(m);
            // Root window (F19): a child only matters if it beats bestValue,
            // so search it with alpha = bestValue. Fail-low children return a
            // bound <= bestValue and are never chosen, so the move is unchanged.
            const float val = -search(child, kHardDepth - 1, kNegInf, -bestValue,
                                      them, deadline, stop);
            // F12: if the deadline or stop tripped while this child was being
            // searched, part of its tree returned a fake 0, so `val` is not a
            // real score. Discard it and keep the best fully searched move.
            if ((stop != nullptr && *stop) ||
                std::chrono::steady_clock::now() > deadline) {
                break;
            }
            if (val > bestValue) {
                bestValue = val;
                bestMove = m;
            }
        }
        return bestMove;
    }

    //---- §4.7 — Fallback chain ----------------------------------------------
    // The single place the "legality is absolute" invariant is enforced:
    // returned move is always legal for pos.toMove().
    //   1. candidate verified legal via pos.isLegal          -> candidate
    //   2. else first entry of the row-major legal list     -> legal[0]
    //   3. else (no placement legal at all)                 -> Move::pass()
    Move finalise(const Position& pos, const Move& candidate,
                 const std::vector<Move>& legal) {
        if (!candidate.isPass() && pos.isLegal(candidate)) {
            return candidate;
        }
        if (!legal.empty()) {
            return legal[0];
        }
        return Move::pass();
    }

}  // namespace

Move chooseAIMove(const Position& pos, AIDifficulty difficulty, StopFlag stop,
                  double komi) {
    // §4.2: sweep once; no useful placement (only own eyes or illegal
    // points remain) => pass.
    std::vector<Move> legal = legalMoves(pos);
    if (legal.empty()) {
        return Move::pass();
    }
    // F01 pass policy: when the opponent has just passed and the AI already
    // wins on area score, passing ends the game instead of filling its own
    // territory. Dead stones are not estimated (the scoring review fixes them).
    if (pos.lastMove() && pos.lastMove()->isPass() &&
        scoreByArea(pos.board(), {}, komi).winner == pos.toMove()) {
        return Move::pass();
    }
    // §4.6: Hard's budget deadline is captured once at the top of the call and
    // polled at every search node entry and after every root child.
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + kHardBudget;

    Move candidate = Move::pass();
    switch (difficulty) {
        case AIDifficulty::Easy:
            candidate = easyMove(legal);
            break;
        case AIDifficulty::Medium:
            candidate = mediumMove(pos, legal, stop);
            break;
        case AIDifficulty::Hard:
            candidate = chooseHard(pos, legal, stop, deadline);
            break;
    }
    return finalise(pos, candidate, legal);
}

//---- T13 — AIPlayer: asynchronous fire / poll / cancel wrapper -------------
//
// std::future lifecycle on pending_ (required §7 comment): the future is
// default-constructed in the ctor (valid() == false). valid() is true ONLY
// between the std::async dispatch in requestMove and the single .get() in
// takeDecision — exactly one .get() ever happens per future (the second
// member of the pair is guarded by the thinking_ flag and by .valid()).
// NOTE (F13): destroying the last future of a std::async task DOES block
// until that task finishes ([futures.async]). Replacing pending_ in
// requestMove and destroying it in ~AIPlayer therefore wait for the old
// search. That wait stays short because every tier now polls the stop flag
// (Hard per node, Medium per root move and reply, Easy finishes immediately), and the
// flag is always flipped before the future is dropped.
//
// Atomic flag cancellation semantics (required §7 comment): requestMove
// CREATES the flag fresh per request (make_shared<atomic<bool>>(false));
// cancel() and ~AIPlayer FLIP it (caller thread only, *stopFlag_ = true);
// the worker POLLS it: Hard at node entry inside search() and after each
// root child in chooseHard(), Medium per root move and reply in mediumMove();
// easyMove returns almost instantly and does not poll. The async lambda
// captures its own COPY of the shared_ptr; stopFlag_ and the worker share
// ownership, so the pointer stays valid for the whole task lifetime —
// including after cancel() drops the class's reference. The 50 ms contract
// (required §7 comment): the cancel() call itself flips two pieces of
// trivial state and returns in microseconds; what 50 ms bounds is the
// SEARCH unwinding at its next poll point — worst case one more node
// expansion, no node is ever interrupted.

AIPlayer::AIPlayer() = default;

AIPlayer::~AIPlayer() {
    // Stop a still-running worker before pending_ is destroyed: the future's
    // destructor waits for the task (std::async semantics above), so flipping
    // the flag first keeps that wait to one poll interval.
    if (thinking_ && stopFlag_ != nullptr) {
        *stopFlag_ = true;
        thinking_ = false;
    }
}

void AIPlayer::requestMove(const Position& pos, AIDifficulty diff, double komi) {
    // 1) Cancel any in-flight operation FIRST (same logic as cancel()): flip
    //    the old flag and drop thinking_. The old future is destroyed when the
    //    new one is assigned below; that waits for the old task to reach its
    //    next poll point and see the flipped flag (see the note above).
    if (thinking_ && stopFlag_ != nullptr) {
        *stopFlag_ = true;
        thinking_ = false;
    }
    // 2) Fresh stop flag, owned via shared_ptr; the lambda below captures a
    //    copy, so the worker's view of the flag has an independent lifetime.
    stopFlag_ = std::make_shared<std::atomic<bool>>(false);
    // 3) Dispatch on a separate thread. std::launch::async is REQUIRED: with
    //    the default policy std::launch::deferred is permitted, under which
    //    the lambda would run on THIS thread inside .get() and takeDecision's
    //    non-blocking contract would be silently broken. pos is copied by
    //    value — the caller may keep mutating or destroying its Position
    //    after this call returns; the worker owns a snapshot.
    auto flag = stopFlag_;
    pending_ = std::async(std::launch::async,
                          [pos, diff, flag, komi] {
                              return chooseAIMove(pos, diff, flag, komi);
                          });
    // 4) Mark in-flight (caller-thread state only; the worker never touches
    //    it — the sole shared state between threads is the atomic flag).
    thinking_ = true;
}

std::optional<Move> AIPlayer::takeDecision() {
    if (!thinking_ || !pending_.valid()) {
        // Idle, already consumed, or cancelled: nothing to hand out. The
        // .valid() check also covers the double-call case after get().
        return std::nullopt;
    }
    // Non-blocking poll (required §7 comment): a SINGLE zero-wait probe —
    // no wait of any duration appears anywhere in this function. This is the
    // contract the future UI (T22) relies on: the caller may pump its event
    // loop between calls no matter how long the search runs.
    if (pending_.wait_for(std::chrono::seconds(0)) !=
        std::future_status::ready) {
        return std::nullopt;   // still thinking; state untouched
    }
    Move mv = pending_.get();  // the one and only .get() for this future
    thinking_ = false;
    return mv;
}

void AIPlayer::cancel() {
    // No-op unless a search is in flight. The whole body obligation is the
    // two flips below — deliberately NO wait and NO join on the future:
    // blocking here would endanger the 50 ms budget even though the task
    // will be killed cooperatively at its next poll point on its own.
    if (!thinking_ || stopFlag_ == nullptr) {
        return;
    }
    *stopFlag_ = true;      // worker sees it at its next Hard poll point
    thinking_ = false;      // caller-thread state; the flag is the only
                            // shared state with the worker thread
}

bool AIPlayer::isThinking() const {
    return thinking_;
}
