#pragma once

// AI-assisted: see QAI22

#include "Position.h"   // const Position&
#include "Types.h"      // Stone / Point / Group

namespace go {

// Heuristic score of `position` from `perspective`'s viewpoint.
// Additive terms: material (x1.0), own atari (-15 per group), opponent
// atari (+15 per group; one weight keeps the score zero-sum), territory estimate (x0.5, reach 4, weights
// 1.0/0.6/0.4/0.15/0.05 for the two smallest path distances per color, taken
// from two DISTINCT stones of that color so one stone can never count
// twice; paths step through empty cells and same-color stones, opponent
// stones block; only empty points contribute).
float evaluatePosition(const Position& position, Stone perspective);

}  // namespace go
