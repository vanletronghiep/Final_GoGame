#pragma once

#include "Board.h"
#include <vector>

// Game Scoring Statistics 
struct ScoreBreakdown 
{   // Alive pieces
    int blackStones = 0;
    int whiteStones = 0;
    // Territory
    int blackTerritory = 0;
    int whiteTerritory = 0;
    // Neutral Intersection that no belong to any Stone
    int neutralPoints = 0;
    // Dead Stones
    int deadBlackStones = 0;
    int deadWhiteStones = 0;
    // Komi Point
    double komi = 0.0;
    // Total Point
    double blackTotal = 0.0;
    double whiteTotal = 0.0;
    // Winner
    Stone winner = Stone::Empty;
    // Saving the owner of each point on the board. Black/White/Empty -> UI Helper
    std::vector<Stone> areaOwner;
    //Agent suggest me not using Abs to calculate - To reduce header pollution
    double margin() const { return blackTotal > whiteTotal ? blackTotal - whiteTotal : whiteTotal - blackTotal; }
};

ScoreBreakdown scoreByArea(const Board& board, const std::vector<bool>& deadStones, double komi);
