#include "Evaluator.h"

#include "Board.h"

#include <vector>

// AI-assisted: see QAI21 and QAI22

namespace go {

namespace {

// Heuristic weighting formulas (roadmap T11):
//   material   = (ownStones - oppStones) * kMaterial
//   atari      = kAtari * (opponent groups with 1 liberty - own groups with 1 liberty)
//   territory  = kTerritoryScale * sum over EMPTY points of (ownInfl - oppInfl)
// where influence at an empty point is the sum of the weights of its two
// smallest path distances to stones of that color (independent per color;
// a path may step through empty cells AND stones of that color, while
// opponent stones block):
//   d:0 -> 1.0 (a stone's own cell stores d=0 but is never summed,
//   only empty points count),
//   d:1 -> 0.6, d:2 -> 0.4, d:3 -> 0.15, d:4 -> 0.05, d>=5 -> 0.
constexpr float kMaterial = 1.0f;
// One weight for both sides keeps the evaluator zero-sum,
// evaluatePosition(p, opp) == -evaluatePosition(p, me), which the Medium
// minimax and the Hard negamax both rely on (F06). The old -15 / +10 pair
// made e(Black) + e(White) = -5 per atari group.
constexpr float kAtari = 15.0f;
constexpr int kReach = 4;

// Influence weight per path distance d = 0..4 (d >= 5 contributes 0).
const float kReachWeights[5] = {1.0f, 0.6f, 0.4f, 0.15f, 0.05f};

constexpr float kTerritoryScale = 0.5f;

// Atari penalty rationale: a group in atari (exactly 1 liberty) can be
// captured on the next opponent move, so it is heavily penalized for
// `perspective` (-15.0 per own group) to keep the AI from leaving
// capturable groups; opponent groups in atari score positive (+15.0)
// as an attacking bonus, since they can be taken for material.

// One BFS queue entry: a candidate (distance, source) pairing for a cell.
// `source` is the cell index of the stone that seeded the wave, so a cell
// can always tell whether an arrival belongs to one of its two stored
// sources (and hence must improve only that source's own slot).
struct TerritoryQueueEntry {
    int index;   // cell index (row * size + col)
    int d;       // path distance from the source
    int source;  // cell index of the source stone
    TerritoryQueueEntry(int _index, int _d, int _source){
        index = _index;
        d = _d;
        source = _source;
    }
};

}  // namespace

// Enumerate every group of `color` on the board, invoking `visit` exactly
// once per group (with the first board-scanned stone of each group as an
// arbitrary representative). `groupAt` is per-point and BFS-seeded at its
// argument, so simply querying every matching point would report each group
// once per stone; we therefore mark every stone of a group as visited the
// first time we see the group and skip stones that already belong to a
// reported group. O(total stones) board scan.
template <typename Fn>
void forEachGroup(const Board& board, Stone color, Fn&& visit) {
    Board visited(board.size());  // marked per stone of a group as it is reported
    for (int row = 0; row < board.size(); ++row) {
        for (int col = 0; col < board.size(); ++col) {
            const Point p{row, col};
            if (board.at(p) != color) continue;
            if (visited.at(p) != Stone::Empty) continue;  // already in a reported group

            const Group group = board.groupAt(p);
            for (const Point& s : group.stones) visited.set(s, color);
            visit(group);
        }
    }
}

float evaluatePosition(const Position& position, Stone perspective) {
    const Board& board = position.board();
    const Stone opp = opponent(perspective);

    // 1) Material: (ownStones - oppStones) * 1.0
    const float material =
        static_cast<float>(board.stoneCount(perspective) - board.stoneCount(opp)) * kMaterial;

    // 2) Atari: -15.0 per own group with exactly 1 liberty (a group in
    //    atari is about to be captured, so `perspective` must not leave
    //    it on the board), +15.0 per opponent group in atari (capturing
    //    it wins material, so it is a bonus). Each group counted once;
    //    0-liberty groups cannot exist in a valid Position (captured
    //    stones are already removed) and 2+ liberties are not atari.
    int ownAtari = 0;
    int oppAtari = 0;
    {
        forEachGroup(board, perspective, [&](const Group& group) {
            if (group.liberties.size() == 1) ++ownAtari;
        });
        forEachGroup(board, opp, [&](const Group& group) {
            if (group.liberties.size() == 1) ++oppAtari;
        });
    }
    const float atari = kAtari * static_cast<float>(oppAtari - ownAtari);

    // 3) Territory: 0.5 * sum over empty points p of (ownInfluence(p) -
    //    oppInfluence(p)). Influence of a color at p is the sum of the
    //    weights kReachWeights[d] over p's two smallest distances to
    //    stones of that color, where distances are shortest 4-adjacent
    //    paths that may step through empty cells and through stones of
    //    the SAME color; opponent stones block (they are never entered
    //    or seeded as blockers' neighbors). One weight if only one
    //    distance is in reach, zero if none; two equidistant distances
    //    from two DISTINCT source stones fill both slots (a lone stone
    //    can never fill both slots). Influence is computed per color
    //    independently, so a point can hold influence from both sides at
    //    once. Only empty points enter the sum: a stone's own cell may
    //    store d1 = 0 plus a second distance (used to route paths through
    //    the cluster), but those stored values are never added.
    //
    // Per color: multi-source top-2 BFS. Each stone of the color seeds
    // the queue once at distance 0, tagged with its own cell index as a
    // unique source id. Every cell (empty or own stone) keeps the two
    // best (distance, source) pairs, slots (d1, s1) and (d2, s2) with
    // d1 <= d2 and s1 != s2; -1 in a slot means "no source recorded" and
    // opponent cells hold none and never enter the queue. When relaxing a
    // traversable neighbour v (empty or own color) with candidate
    // nd = d + 1 for source s:
    //  - no source recorded yet: slot 1 := (nd, s);
    //  - s is slot 1's source: accept only a strict improvement nd < d1
    //    (a stone's own loop-around paths must NOT fill slot 2);
    //  - s is slot 2's source: accept only a strict improvement nd < d2;
    //  - s is new: nd <= d1 shifts slot 1 into slot 2 (d2 := d1,
    //    s2 := s1) and slot 1 := (nd, s); else a free slot 2 or
    //    nd < d2 upgrades slot 2; otherwise discard.
    // The `<=` keeps two equidistant DISTINCT sources both contributing
    // (a second stone beside the first still adds its 0.9); the distinct
    // requirement is what keeps a lone stone from double-counting itself.
    // Only pops with d < kReach relax (weights past 4 are zero and every
    // step is 1, so nothing later can be better), and a pop is stale when
    // its (distance, source) pair matches neither stored pair. Because the
    // queue pops in nondecreasing d, a source's first arrival at a cell is
    // its shortest passable distance, slot updates per cell are bounded by
    // a small constant (stored d lies in 0..4), and the whole color BFS
    // is O(n^2), making the evaluation O(n^2) overall.
    //
    // Note: distances are path distances (own stones passable, opponent
    // stones blocking), not raw Manhattan, so values differ from the old
    // O(n^4) Manhattan scan on multi-stone boards; single-stone boards
    // are unchanged (one source, nothing to route around).
    // Accumulated in double (up to n^2*2 weighted terms far exceed
    // float's exact integer range) and cast once at the end.
    const int n = board.size();
    const int n2 = n * n;
    const auto cellIndex = [n](int row, int col) { return row * n + col; };

    double territorySum = 0.0;
    for (const Stone color : {perspective, opp}) {
        const int sign = (color == perspective) ? 1 : -1;

        // Per color: multi-source top-2 BFS with DISTINCT sources.
        // Every stone of the color seeds the queue at distance 0, tagged
        // with its own cell index as a unique source id. Each cell keeps
        // the two best (distance, source) pairs across two distinct
        // sources: slots (d1, s1) and (d2, s2) with d1 <= d2 and
        // s1 != s2; -1 = "no source recorded". Opponent cells hold
        // nothing and never enter the queue.
        std::vector<int> d1(n2, -1);  // closest distance, -1 = none
        std::vector<int> d2(n2, -1);  // second closest, -1 = none
        std::vector<int> s1(n2, -1);  // source id for slot 1
        std::vector<int> s2(n2, -1);  // source id for slot 2
        std::vector<TerritoryQueueEntry> queue;  // FIFO entries
        queue.reserve(n2 * 2);
        for (int row = 0; row < n; ++row) {
            for (int col = 0; col < n; ++col) {
                if (board.at({row, col}) == color) {
                    const int i = cellIndex(row, col);
                    d1[i] = 0;  // every own stone is a source at distance 0
                    s1[i] = i;
                    queue.push_back(TerritoryQueueEntry(i, 0, i));
                }
            }
        }

        const int kRowDelta[4] = {-1, 1, 0, 0};
        const int kColDelta[4] = {0, 0, -1, 1};
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const int i = queue[head].index;
            const int d = queue[head].d;
            const int src = queue[head].source;
            // Stale check on the (distance, source) pair, not distance
            // alone: a distance can be shared by two distinct sources.
            const bool inSlot1 = (d1[i] == d && s1[i] == src);
            const bool inSlot2 = (d2[i] == d && s2[i] == src);
            if (!inSlot1 && !inSlot2) continue;
            if (d >= kReach) continue;  // heavier weights only remain
            const int row = i / n;
            const int col = i % n;
            for (int dir = 0; dir < 4; ++dir) {
                const int nr = row + kRowDelta[dir];
                const int nc = col + kColDelta[dir];
                if (nr < 0 || nr >= n || nc < 0 || nc >= n) continue;
                const Stone cell = board.at({nr, nc});
                if (cell != Stone::Empty && cell != color) continue;  // opponent blocks
                const int ni = cellIndex(nr, nc);
                const int nd = d + 1;
                // Accept candidate (nd, src) into cell ni:
                if (s1[ni] == src) {
                    // Same source as slot 1: only a strict improvement of
                    // its own slot counts (looping around a stone must not
                    // fill the second slot with itself).
                    if (nd < d1[ni]) {
                        d1[ni] = nd;
                        queue.push_back(TerritoryQueueEntry(ni, nd, src));
                    }
                } else if (s2[ni] == src) {
                    // Same source as slot 2: strict improvement only.
                    if (nd < d2[ni]) {
                        d2[ni] = nd;
                        queue.push_back(TerritoryQueueEntry(ni, nd, src));
                    }
                } else if (d1[ni] < 0 || nd <= d1[ni]) {
                    // New source at or ahead of slot 1: shift slot 1 down
                    // to slot 2, then take slot 1. The `<=` lets a second
                    // equidistant stone contribute its own weight.
                    if (d1[ni] >= 0) {
                        d2[ni] = d1[ni];
                        s2[ni] = s1[ni];
                    }
                    d1[ni] = nd;
                    s1[ni] = src;
                    queue.push_back(TerritoryQueueEntry(ni, nd, src));
                } else if (d2[ni] < 0 || nd < d2[ni]) {
                    // New source fitting slot 2 (free or a strict upgrade).
                    d2[ni] = nd;
                    s2[ni] = src;
                    queue.push_back(TerritoryQueueEntry(ni, nd, src));
                }
                // anything else: discard (neither slot improves)
            }
        }

        // Only empty points count: a stone's stored distances route paths
        // through the cluster but are never added themselves.
        for (int row = 0; row < n; ++row) {
            for (int col = 0; col < n; ++col) {
                if (board.at({row, col}) != Stone::Empty) continue;
                const int i = cellIndex(row, col);
                double infl = 0.0;
                if (d1[i] >= 0 && d1[i] <= kReach) infl += kReachWeights[d1[i]];
                if (d2[i] >= 0 && d2[i] <= kReach) infl += kReachWeights[d2[i]];
                territorySum += (sign > 0) ? infl : -infl;
            }
        }
    }
    const float territory = kTerritoryScale * static_cast<float>(territorySum);

    return material + atari + territory;
}

}  // namespace go
