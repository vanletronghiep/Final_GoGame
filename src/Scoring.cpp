#include "Scoring.h"

namespace 
{
    // Removing Dead Stones
    Board removeDeadStones(const Board& board, const std::vector<bool>& deadStones, ScoreBreakdown& score)
    {
        // cloning the board state, remove dead stones from the board - Stone::Empty, also recording deadstones to score struct
        Board alive = board;
        for (int row = 0; row < board.size(); ++row) 
        {
            for (int col = 0; col < board.size(); ++col) 
            {
                // Get Point
                const Point point{row, col};
                // 1D Index
                const auto index = static_cast<std::size_t>(row * board.size() + col);
                // Get Stone State
                const Stone stone = board.at(point);
                // Skip this Intersection if satisfied these conditions
                // Empty -> No dead stone
                // Out of bounds
                // Alive stones
                if (stone == Stone::Empty || index >= deadStones.size() || !deadStones[index]) continue;
                // dead 
                if (stone == Stone::Black) ++score.deadBlackStones;
                else ++score.deadWhiteStones;
                
                // remove by replace state to empty
                alive.set(point, Stone::Empty);
            }
        }
        return alive;
    }
    // Using BFS/DFS/ Flood Fill Algorithm to define territory
    void fillEmptyRegion(const Board& board, Point start, std::vector<char>& visited, ScoreBreakdown& score)
    // Point start - Started point for flood fill algo
    {
        // BFS - Flood Fill Implementation
        const int size = board.size();
        // saving all visited points
        std::vector<Point> region;
        std::vector<Point> frontier{start};
        visited[start.row * size + start.col] = 1;
        bool touchesBlack = false;
        bool touchesWhite = false;

        while (!frontier.empty()) 
        {
            const Point current = frontier.back();
            frontier.pop_back();
            region.push_back(current);
            for (const Point& next : board.neighbors(current)) 
            {
                const Stone stone = board.at(next);
                if (stone == Stone::Black) touchesBlack = true; 
                else if (stone == Stone::White) touchesWhite = true;
                else if (!visited[next.row * size + next.col]) 
                {
                    visited[next.row * size + next.col] = 1;
                    frontier.push_back(next);
                }
            }
        }

        Stone owner = Stone::Empty;
        // touch black without touching white => owner black
        if (touchesBlack && !touchesWhite) 
        {
            owner = Stone::Black;
            score.blackTerritory += static_cast<int>(region.size());
        } 
        else if (touchesWhite && !touchesBlack) 
        {
            owner = Stone::White;
            score.whiteTerritory += static_cast<int>(region.size());
        } 
        else score.neutralPoints += static_cast<int>(region.size());
        
        // merging point to owner
        for (const Point& point : region) 
        {
            score.areaOwner[point.row * size + point.col] = owner;
        }
    }

}

// Calculate Score function
ScoreBreakdown scoreByArea(const Board& board, const std::vector<bool>& deadStones, double komi)
{
    ScoreBreakdown score;
    score.komi = komi;
    // initialize area Owner, size = board.area(), initial value = empty
    score.areaOwner.assign(static_cast<std::size_t>(board.area()), Stone::Empty);
    // clear dead stones
    const Board alive = removeDeadStones(board, deadStones, score);
    // char is more efficient than bool in this case
    std::vector<char> visited(static_cast<std::size_t>(board.area()), 0);
    //
    for (int row = 0; row < board.size(); ++row) 
    {
        for (int col = 0; col < board.size(); ++col) 
        {
            const Point point{row, col};
            const Stone stone = alive.at(point);
            // Mark black stone
            if (stone == Stone::Black) 
            {
                ++score.blackStones;
                score.areaOwner[row * board.size() + col] = Stone::Black;
            } 
            // Mark white stone
            else if (stone == Stone::White) 
            {
                ++score.whiteStones;
                score.areaOwner[row * board.size() + col] = Stone::White;
            } 
            // starting Flood Fill algorithm, every empty interconnected point will mark visited
            else if (!visited[row * board.size() + col]) 
            {
                fillEmptyRegion(alive, point, visited, score);
            }
        }
    }
    // calculate total score 
    score.blackTotal = score.blackStones + score.blackTerritory;
    score.whiteTotal = score.whiteStones + score.whiteTerritory + komi; // komi for white (black go first)
    if (score.blackTotal > score.whiteTotal) score.winner = Stone::Black;
    else if (score.whiteTotal > score.blackTotal) score.winner = Stone::White;
    // No need to handle draw case due to score.winner default value = empty
    return score;
}
