// AI-assisted: see AI62 in markdown/AI_Usage.md

#include "Game.h"
#include "Position.h"
#include "Scoring.h"
#include "Board.h"
#include "Types.h"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_totalTests = 0;
int g_passedTests = 0;
int g_failedTests = 0;

void check(bool condition, const std::string& tcId, const std::string& testName, const std::string& details = "")
{
    ++g_totalTests;
    if (condition) {
        ++g_passedTests;
        std::cout << "[PASS] " << tcId << ": " << testName;
        if (!details.empty()) {
            std::cout << " (" << details << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "[FAIL] " << tcId << ": " << testName;
        if (!details.empty()) {
            std::cout << " (" << details << ")";
        }
        std::cout << "\n";
    }
}

bool approxEqual(double a, double b, double epsilon = 0.001)
{
    return std::fabs(a - b) < epsilon;
}

// =========================================================================
// Category 1: Configuration, Initialization & Helper Labels (TC01 - TC04)
// =========================================================================

void testTC01_DefaultGameConfigAndInitialization()
{
    Game game;
    const GameConfig& cfg = game.config();

    bool ok = (cfg.boardSize == 19) &&
              (cfg.mode == GameMode::PlayerVsPlayer) &&
              (cfg.difficulty == Difficulty::Medium) &&
              (cfg.humanColor == Stone::Black) &&
              approxEqual(cfg.komi, 7.5) &&
              (game.board().size() == 19) &&
              game.board().isEmpty() &&
              (game.toMove() == Stone::Black) &&
              (game.phase() == Phase::Playing) &&
              game.moves().empty() &&
              (game.deadStones().size() == 361) &&
              !game.isAIGame() &&
              (game.aiColor() == Stone::Empty) &&
              !game.isAITurn() &&
              !game.canUndo() &&
              !game.canRedo();

    check(ok, "TC01", "Default GameConfig & initialization (19x19 PvP)",
          "Board 19x19 empty, Black to move, Phase::Playing, deadStones=361");
}

void testTC02_CustomPvAIConfigurationWhiteHuman()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.mode = GameMode::PlayerVsAI;
    cfg.difficulty = Difficulty::Hard;
    cfg.humanColor = Stone::White;
    cfg.komi = 5.5;

    Game game(cfg);

    bool ok = (game.board().size() == 9) &&
              (game.deadStones().size() == 81) &&
              game.isAIGame() &&
              (game.aiColor() == Stone::Black) &&
              (game.toMove() == Stone::Black) &&
              game.isAITurn() &&
              approxEqual(game.config().komi, 5.5);

    check(ok, "TC02", "Custom PvAI configuration (9x9, Hard, Human=White)",
          "aiColor is Black, isAITurn() is true on turn 1");
}

void testTC03_DifficultyNamesAndPlayerLabels()
{
    bool diffOk = (difficultyName(Difficulty::Easy) == "Easy") &&
                  (difficultyName(Difficulty::Medium) == "Medium") &&
                  (difficultyName(Difficulty::Hard) == "Hard") &&
                  (difficultyName(static_cast<Difficulty>(99)) == "Unknown");

    Game pvpGame;
    bool pvpLabelsOk = (pvpGame.playerLabel(Stone::Black) == "Player 1 (Black)") &&
                       (pvpGame.playerLabel(Stone::White) == "Player 2 (White)");

    GameConfig aiCfg;
    aiCfg.mode = GameMode::PlayerVsAI;
    aiCfg.difficulty = Difficulty::Easy;
    aiCfg.humanColor = Stone::Black;
    Game aiGame(aiCfg);

    bool aiLabelsOk = (aiGame.playerLabel(Stone::Black) == "You (Black)") &&
                      (aiGame.playerLabel(Stone::White) == "AI Easy (White)");

    check(diffOk && pvpLabelsOk && aiLabelsOk, "TC03", "difficultyName() & playerLabel() formatting",
          "PvP and PvAI labels formatted accurately for all difficulties");
}

void testTC04_BoardSizeClampingPropagation()
{
    GameConfig cfgSmall;
    cfgSmall.boardSize = 1; // Below minSize (2)
    Game gameSmall(cfgSmall);

    GameConfig cfgLarge;
    cfgLarge.boardSize = 50; // Above maxSize (19)
    Game gameLarge(cfgLarge);

    bool ok = (gameSmall.board().size() == 2) &&
              (gameSmall.deadStones().size() == 4) &&
              (gameLarge.board().size() == 19) &&
              (gameLarge.deadStones().size() == 361);

    check(ok, "TC04", "Boundary board size clamping propagation",
          "Size 1 clamped to 2x2 (4 cells); Size 50 clamped to 19x19 (361 cells)");
}

// =========================================================================
// Category 2: Move Execution, Captures & Validation Delegation (TC05 - TC08)
// =========================================================================

void testTC05_ValidMovePlacementAndMoveReport()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    Move m = Move::place(Point{4, 4});
    MoveReport report = game.play(m);

    bool ok = report.ok() &&
              (report.error == MoveError::None) &&
              (report.player == Stone::Black) &&
              (report.move == m) &&
              report.captured.empty() &&
              !report.enteredScoring &&
              (game.board().at(Point{4, 4}) == Stone::Black) &&
              (game.toMove() == Stone::White) &&
              (game.moves().size() == 1) &&
              (game.moves().back() == m) &&
              game.canUndo() &&
              !game.canRedo();

    check(ok, "TC05", "Valid stone placement & MoveReport metadata",
          "Black places at (4,4), turn switches to White, undo enabled");
}

void testTC06_CaptureReportingInGamePlay()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // Surround White stone at (0,0) using Black at (0,1) and (1,0)
    game.play(Move::place(Point{0, 1})); // B
    game.play(Move::place(Point{0, 0})); // W in corner with 1 liberty at (1,0)
    MoveReport report = game.play(Move::place(Point{1, 0})); // B captures (0,0)

    bool ok = report.ok() &&
              (report.player == Stone::Black) &&
              (report.captured.size() == 1) &&
              (report.captured[0] == Point{0, 0}) &&
              (game.board().at(Point{0, 0}) == Stone::Empty) &&
              (game.position().capturesBy(Stone::Black) == 1);

    check(ok, "TC06", "Capture reporting in MoveReport & Position",
          "Corner stone at (0,0) captured and returned in MoveReport::captured");
}

void testTC07_InvalidMovesRejectedWithoutStateMutation()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    game.play(Move::place(Point{2, 2})); // B at (2,2)

    // 1. OffBoard move by White
    MoveReport repOff = game.play(Move::place(Point{-1, 0}));
    // 2. Occupied move by White at (2,2)
    MoveReport repOcc = game.play(Move::place(Point{2, 2}));

    // Set up suicide for White at (0,0): Black at (0,1) and (1,0)
    game.play(Move::place(Point{5, 5})); // W
    game.play(Move::place(Point{0, 1})); // B
    game.play(Move::place(Point{5, 6})); // W
    game.play(Move::place(Point{1, 0})); // B
    // 3. Suicide move by White at (0,0)
    MoveReport repSui = game.play(Move::place(Point{0, 0}));

    bool ok = !repOff.ok() && (repOff.error == MoveError::OffBoard) &&
              !repOcc.ok() && (repOcc.error == MoveError::Occupied) &&
              !repSui.ok() && (repSui.error == MoveError::Suicide) &&
              (game.toMove() == Stone::White) &&
              (game.moves().size() == 5); // Only the 5 valid moves recorded

    check(ok, "TC07", "Invalid moves (OffBoard, Occupied, Suicide) rejected cleanly",
          "Failed trial moves do not push to undoStack_ or mutate current_");
}

void testTC08_SuperkoRejectionThroughGamePlay()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // Standard Ko setup on edge/corner:
    // Black: (0,1), (1,0), (1,2), (2,1)
    // White: (0,2), (1,3), (2,2)
    game.play(Move::place(Point{0, 1})); // B
    game.play(Move::place(Point{0, 2})); // W
    game.play(Move::place(Point{1, 0})); // B
    game.play(Move::place(Point{1, 3})); // W
    game.play(Move::place(Point{2, 1})); // B
    game.play(Move::place(Point{2, 2})); // W
    game.play(Move::place(Point{1, 2})); // B (now White plays at (1,1) to capture (1,2))

    MoveReport wCap = game.play(Move::place(Point{1, 1})); // W captures B at (1,2)
    // Immediate recapture by Black at (1,2) recreates prior board state -> Superko
    MoveReport bKo = game.play(Move::place(Point{1, 2}));

    bool ok = wCap.ok() && (wCap.captured.size() == 1) &&
              !bKo.ok() && (bKo.error == MoveError::Superko) &&
              (game.toMove() == Stone::Black);

    check(ok, "TC08", "Positional Superko rejection through Game::play()",
          "Immediate Ko recapture rejected with MoveError::Superko");
}

// =========================================================================
// Category 3: Phase Transitions & Game Lifecycle State Machine (TC09 - TC13)
// =========================================================================

void testTC09_TwoConsecutivePassesTriggerScoringPhase()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    MoveReport pass1 = game.play(Move::pass()); // B pass (consecutivePasses = 1)
    bool midOk = pass1.ok() && !pass1.enteredScoring && (game.phase() == Phase::Playing);

    MoveReport pass2 = game.play(Move::pass()); // W pass (consecutivePasses = 2)
    bool endOk = pass2.ok() && pass2.enteredScoring && (game.phase() == Phase::Scoring);

    check(midOk && endOk, "TC09", "Two consecutive passes transition Playing -> Scoring",
          "First pass stays Playing; second consecutive pass sets Phase::Scoring and enteredScoring=true");
}

void testTC10_NonConsecutivePassesDoNotTriggerScoring()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    game.play(Move::pass());                // B pass (1)
    game.play(Move::place(Point{4, 4}));    // W places stone -> resets consecutivePasses to 0
    MoveReport pass2 = game.play(Move::pass()); // B pass (1)

    bool ok = pass2.ok() &&
              !pass2.enteredScoring &&
              (game.phase() == Phase::Playing) &&
              (game.position().consecutivePasses() == 1);

    check(ok, "TC10", "Non-consecutive passes separated by stone placement stay in Playing",
          "Intervening placement resets pass counter; phase remains Phase::Playing");
}

void testTC11_PlayRejectedWhenPhaseNotPlaying()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    game.play(Move::pass());
    game.play(Move::pass()); // Now in Phase::Scoring

    MoveReport repScoring = game.play(Move::place(Point{3, 3}));
    MoveReport repPassScoring = game.play(Move::pass());

    game.acceptScore(); // Now in Phase::Finished
    MoveReport repFinished = game.play(Move::place(Point{4, 4}));

    bool ok = !repScoring.ok() && (repScoring.error == MoveError::GameNotInProgress) &&
              !repPassScoring.ok() && (repPassScoring.error == MoveError::GameNotInProgress) &&
              !repFinished.ok() && (repFinished.error == MoveError::GameNotInProgress);

    check(ok, "TC11", "Move attempts in Scoring or Finished phase return GameNotInProgress",
          "Both stone placements and passes blocked outside Phase::Playing");
}

void testTC12_ResumePlayFromScoringPhase()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // Invalid call while Playing
    bool invalidResume = game.resumePlay();

    game.play(Move::place(Point{2, 2})); // B
    game.play(Move::pass());             // W
    game.play(Move::pass());             // B -> enters Phase::Scoring

    game.toggleDeadGroup(Point{2, 2});   // Mark (2,2) dead
    bool wasDead = game.isDead(Point{2, 2});

    bool validResume = game.resumePlay();
    MoveReport nextMove = game.play(Move::place(Point{3, 3})); // W plays after resume

    bool ok = !invalidResume &&
              wasDead &&
              validResume &&
              (game.phase() == Phase::Playing) &&
              !game.isDead(Point{2, 2}) &&
              nextMove.ok() &&
              (game.position().consecutivePasses() == 0);

    check(ok, "TC12", "resumePlay() reverts Scoring -> Playing and clears passes/deadStones",
          "Dead stones reset, consecutivePasses cleared to 0, subsequent moves accepted");
}

void testTC13_AcceptScoreLocksFinishedPhase()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    bool earlyAccept = game.acceptScore(); // False in Playing

    game.play(Move::place(Point{4, 4}));
    game.play(Move::pass());
    game.play(Move::pass()); // Enters Phase::Scoring

    bool validAccept = game.acceptScore();
    bool secondAccept = game.acceptScore(); // False in Finished
    bool resumeAfterFinish = game.resumePlay(); // False in Finished

    bool ok = !earlyAccept &&
              validAccept &&
              (game.phase() == Phase::Finished) &&
              !secondAccept &&
              !resumeAfterFinish &&
              !game.canUndo() &&
              !game.canRedo() &&
              !game.undo() &&
              !game.redo();

    check(ok, "TC13", "acceptScore() transitions Scoring -> Finished and locks undo/redo",
          "Finished phase disables undo, redo, resumePlay, and further moves");
}

// =========================================================================
// Category 4: Single-Step Undo, Redo & History Branching (TC14 - TC17)
// =========================================================================

void testTC14_SingleStepUndoAndRedoStateRestoration()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    std::uint64_t initialHash = game.board().hash();
    game.play(Move::place(Point{4, 4})); // B
    std::uint64_t afterMoveHash = game.board().hash();

    bool undoOk = game.undo();
    bool stateAfterUndo = (game.board().at(Point{4, 4}) == Stone::Empty) &&
                          (game.board().hash() == initialHash) &&
                          (game.toMove() == Stone::Black) &&
                          game.moves().empty() &&
                          !game.canUndo() &&
                          game.canRedo();

    bool redoOk = game.redo();
    bool stateAfterRedo = (game.board().at(Point{4, 4}) == Stone::Black) &&
                          (game.board().hash() == afterMoveHash) &&
                          (game.toMove() == Stone::White) &&
                          (game.moves().size() == 1) &&
                          game.canUndo() &&
                          !game.canRedo();

    check(undoOk && stateAfterUndo && redoOk && stateAfterRedo,
          "TC14", "Single-step undo() and redo() full snapshot restoration",
          "Board, Zobrist hash, turn, and move list restored across undo/redo");
}

void testTC15_UndoFromScoringPhaseBackToPlaying()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    game.play(Move::pass()); // B pass (1)
    game.play(Move::pass()); // W pass (2) -> Phase::Scoring

    bool inScoring = (game.phase() == Phase::Scoring);
    bool undone = game.undo(); // Undo W's pass

    bool backInPlaying = (game.phase() == Phase::Playing) &&
                         (game.toMove() == Stone::White) &&
                         (game.position().consecutivePasses() == 1);

    bool redone = game.redo(); // Redo W's pass -> back to Phase::Scoring
    bool backInScoring = (game.phase() == Phase::Scoring);

    check(inScoring && undone && backInPlaying && redone && backInScoring,
          "TC15", "Undo from Phase::Scoring reverts to Phase::Playing with 1 pass",
          "Phase transitions reversibly across undo() and redo()");
}

void testTC16_BranchingPlayClearsRedoStackAndRedoMovesOrder()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    Move m1 = Move::place(Point{1, 1});
    Move m2 = Move::place(Point{2, 2});
    Move m3 = Move::place(Point{3, 3});

    game.play(m1);
    game.play(m2);
    game.play(m3);

    game.undo(); // Undoes m3
    game.undo(); // Undoes m2

    // redoMoves() should list moves in chronological redo order: m2 then m3
    std::vector<Move> pendingRedo = game.redoMoves();
    bool orderOk = (pendingRedo.size() == 2) &&
                   (pendingRedo[0] == m2) &&
                   (pendingRedo[1] == m3);

    // Now branch with a new move m4
    Move m4 = Move::place(Point{7, 7});
    game.play(m4);

    bool branchClearedRedo = !game.canRedo() && game.redoMoves().empty();

    check(orderOk && branchClearedRedo,
          "TC16", "redoMoves() chronological ordering and redoStack_ clearing on new move",
          "redoMoves() returns [m2, m3]; playing m4 clears redo stack");
}

void testTC17_ResetClearsBoardHistoryAndStacks()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    game.play(Move::place(Point{3, 3}));
    game.play(Move::pass());
    game.play(Move::pass()); // Scoring phase
    game.undo();             // Populate redoStack_

    game.reset();

    bool ok = game.board().isEmpty() &&
              (game.phase() == Phase::Playing) &&
              (game.toMove() == Stone::Black) &&
              game.moves().empty() &&
              !game.canUndo() &&
              !game.canRedo() &&
              game.redoMoves().empty();

    check(ok, "TC17", "reset() restores fresh initial game state and clears stacks",
          "Board emptied, phase reset to Playing, undo/redo stacks cleared");
}

// =========================================================================
// Category 5: Turn-Based PvAI Undo/Redo (`undoTurn` & `redoTurn`) (TC18 - TC20)
// =========================================================================

void testTC18_PvAIUndoTurnAndRedoTurnTwoStepCycle()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.mode = GameMode::PlayerVsAI;
    cfg.humanColor = Stone::Black;
    Game game(cfg);

    // Human (Black) plays (3,3), then AI (White) plays (6,6)
    game.play(Move::place(Point{3, 3}));
    game.play(Move::place(Point{6, 6}));

    // Now it is Human's turn (Black), with 2 moves on stack
    int undoneSteps = game.undoTurn();
    bool afterUndoOk = (undoneSteps == 2) &&
                       game.board().isEmpty() &&
                       (game.toMove() == Stone::Black) &&
                       !game.isAITurn() &&
                       (game.redoMoves().size() == 2);

    int redoneSteps = game.redoTurn();
    bool afterRedoOk = (redoneSteps == 2) &&
                       (game.board().at(Point{3, 3}) == Stone::Black) &&
                       (game.board().at(Point{6, 6}) == Stone::White) &&
                       (game.toMove() == Stone::Black);

    check(afterUndoOk && afterRedoOk,
          "TC18", "PvAI undoTurn() and redoTurn() rewind/replay both AI and human moves (2 steps)",
          "undoTurn() returns 2 and restores Human turn; redoTurn() returns 2");
}

void testTC19_PvAIUndoTurnRollbackWhenAIGoesFirst()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.mode = GameMode::PlayerVsAI;
    cfg.humanColor = Stone::White; // AI is Black and goes first!
    Game game(cfg);

    // AI (Black) makes the very first move at (4,4)
    game.play(Move::place(Point{4, 4}));
    // Now it is Human's turn (White), with only 1 move in history (AI's opening move)

    int steps = game.undoTurn();

    // Since undoing 1 move leaves toMove() == Black (AI), and stack is then empty,
    // undoTurn() must roll back via redo() and return 0!
    bool ok = (steps == 0) &&
              (game.board().at(Point{4, 4}) == Stone::Black) &&
              (game.toMove() == Stone::White) &&
              (game.moves().size() == 1) &&
              !game.canRedo();

    check(ok, "TC19", "PvAI undoTurn() rollback protection when AI played first move",
          "Returns 0 and auto-redoes AI opening move so Human is not stranded on AI's turn");
}

void testTC20_PvPUndoTurnAndRedoTurnSingleStep()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.mode = GameMode::PlayerVsPlayer;
    Game game(cfg);

    game.play(Move::place(Point{1, 1})); // B
    game.play(Move::place(Point{2, 2})); // W

    int uSteps = game.undoTurn();
    bool uOk = (uSteps == 1) && (game.toMove() == Stone::White) && (game.moves().size() == 1);

    int rSteps = game.redoTurn();
    bool rOk = (rSteps == 1) && (game.toMove() == Stone::Black) && (game.moves().size() == 2);

    check(uOk && rOk, "TC20", "PvP undoTurn() and redoTurn() execute exactly 1 step",
          "In PlayerVsPlayer mode, undoTurn/redoTurn delegate to single-step undo/redo");
}

// =========================================================================
// Category 6: Dead Group Toggling & End-to-End Scoring Integration (TC21 - TC22)
// =========================================================================

void testTC21_ToggleDeadGroupConnectedChainAndGuards()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    Game game(cfg);

    // Connected Black chain: (1,1), (1,2), (2,2)
    game.play(Move::place(Point{1, 1})); // B
    game.play(Move::place(Point{7, 7})); // W
    game.play(Move::place(Point{1, 2})); // B
    game.play(Move::place(Point{7, 8})); // W
    game.play(Move::place(Point{2, 2})); // B

    // Guard check 1: toggleDeadGroup must fail during Phase::Playing
    bool toggleWhilePlaying = game.toggleDeadGroup(Point{1, 1});

    // Enter Phase::Scoring
    game.play(Move::pass()); // W
    game.play(Move::pass()); // B

    // Guard check 2: toggleDeadGroup must fail on Empty intersection and OffBoard point
    bool toggleEmpty = game.toggleDeadGroup(Point{0, 0});
    bool toggleOffBoard = game.toggleDeadGroup(Point{-1, -1});
    bool isDeadOffBoard = game.isDead(Point{99, 99});

    // Toggle connected group dead via (1,1)
    bool toggleDeadOk = game.toggleDeadGroup(Point{1, 1});
    bool allMarkedDead = game.isDead(Point{1, 1}) &&
                         game.isDead(Point{1, 2}) &&
                         game.isDead(Point{2, 2}) &&
                         !game.isDead(Point{7, 7});

    // Toggle again via (2,2) -> should revive the entire 3-stone chain
    bool toggleAliveOk = game.toggleDeadGroup(Point{2, 2});
    bool allRevived = !game.isDead(Point{1, 1}) &&
                      !game.isDead(Point{1, 2}) &&
                      !game.isDead(Point{2, 2});

    check(!toggleWhilePlaying && !toggleEmpty && !toggleOffBoard && !isDeadOffBoard &&
          toggleDeadOk && allMarkedDead && toggleAliveOk && allRevived,
          "TC21", "toggleDeadGroup() flood-fills connected chain & enforces phase/bounds guards",
          "3-stone chain toggled dead and revived atomically; invalid calls return false");
}

void testTC22_EndToEndGameScoreCalculationWithDeadGroup()
{
    GameConfig cfg;
    cfg.boardSize = 9;
    cfg.komi = 7.5;
    Game game(cfg);

    // Black encloses top-left 2x2 corner ((0,0),(0,1),(1,0),(1,1) = 4 territory)
    // using walls at (0,2), (1,2), (2,0), (2,1), (2,2) = 5 Black stones.
    // White places 1 invading stone at (0,0) inside Black's corner, and 1 living stone at (8,8).
    game.play(Move::place(Point{0, 2})); // B
    game.play(Move::place(Point{0, 0})); // W (invader inside Black corner)
    game.play(Move::place(Point{1, 2})); // B
    game.play(Move::place(Point{8, 8})); // W (living stone)
    game.play(Move::place(Point{2, 0})); // B
    game.play(Move::pass());             // W
    game.play(Move::place(Point{2, 1})); // B
    game.play(Move::pass());             // W
    game.play(Move::place(Point{2, 2})); // B

    // Enter Scoring
    game.play(Move::pass()); // W
    game.play(Move::pass()); // B -> Scoring

    // Mark invading White stone at (0,0) as dead
    bool toggled = game.toggleDeadGroup(Point{0, 0});
    ScoreBreakdown sb = game.score();

    // With W at (0,0) marked dead:
    // Black has 5 stones + 4 enclosed corner territory ((0,0), (0,1), (1,0), (1,1)) = 9.0
    // White has 1 alive stone at (8,8) + 0 territory + 7.5 komi = 8.5
    // Dead White stones = 1
    // Winner = Black by 0.5!
    bool ok = toggled &&
              (sb.blackStones == 5) &&
              (sb.blackTerritory == 4) &&
              (sb.whiteStones == 1) &&
              (sb.deadWhiteStones == 1) &&
              approxEqual(sb.blackTotal, 9.0) &&
              approxEqual(sb.whiteTotal, 8.5) &&
              (sb.winner == Stone::Black) &&
              approxEqual(sb.margin(), 0.5);

    check(ok, "TC22", "End-to-end Game::score() integration with dead group resolution",
          "Black: 5 stones + 4 corner territory = 9.0 vs White: 1 stone + 7.5 komi = 8.5");
}

} // namespace

int main()
{
    std::cout << "=================================================================\n";
    std::cout << "Running T08 Game Lifecycle & Undo/Redo Unit Tests (tests/t08_tests.cpp)\n";
    std::cout << "=================================================================\n";

    // Category 1
    testTC01_DefaultGameConfigAndInitialization();
    testTC02_CustomPvAIConfigurationWhiteHuman();
    testTC03_DifficultyNamesAndPlayerLabels();
    testTC04_BoardSizeClampingPropagation();

    // Category 2
    testTC05_ValidMovePlacementAndMoveReport();
    testTC06_CaptureReportingInGamePlay();
    testTC07_InvalidMovesRejectedWithoutStateMutation();
    testTC08_SuperkoRejectionThroughGamePlay();

    // Category 3
    testTC09_TwoConsecutivePassesTriggerScoringPhase();
    testTC10_NonConsecutivePassesDoNotTriggerScoring();
    testTC11_PlayRejectedWhenPhaseNotPlaying();
    testTC12_ResumePlayFromScoringPhase();
    testTC13_AcceptScoreLocksFinishedPhase();

    // Category 4
    testTC14_SingleStepUndoAndRedoStateRestoration();
    testTC15_UndoFromScoringPhaseBackToPlaying();
    testTC16_BranchingPlayClearsRedoStackAndRedoMovesOrder();
    testTC17_ResetClearsBoardHistoryAndStacks();

    // Category 5
    testTC18_PvAIUndoTurnAndRedoTurnTwoStepCycle();
    testTC19_PvAIUndoTurnRollbackWhenAIGoesFirst();
    testTC20_PvPUndoTurnAndRedoTurnSingleStep();

    // Category 6
    testTC21_ToggleDeadGroupConnectedChainAndGuards();
    testTC22_EndToEndGameScoreCalculationWithDeadGroup();

    std::cout << "-----------------------------------------------------------------\n";
    std::cout << "Execution Summary: " << g_passedTests << "/" << g_totalTests << " passed";
    if (g_failedTests > 0) {
        std::cout << " (" << g_failedTests << " FAILED)";
    }
    std::cout << "\n=================================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}

