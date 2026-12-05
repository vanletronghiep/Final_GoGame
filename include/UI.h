// AI-assisted: see AI111 in markdown/AI_Usage.md
#pragma once

#include "AI.h"
#include "Audio.h"
#include "BoardView.h"
#include "Game.h"
#include "Gui.h"
#include "Screens.h"
#include "Settings.h"

#include <SFML/Graphics.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Top-level desktop UI controller: owns the window, game loop, board view, AI, audio, and dialogs.
class UI {
public:
    UI();
    ~UI();

    // Runs the main application loop (processEvents -> update -> render) until the window closes.
    void run();

private:
    friend struct ScoringUITestAccess;

    // Polls input/window events, advances frame state by dt, and renders the current frame.
    void processEvents();
    void handleInput(sf::Vector2f mousePos, bool mousePressed, bool mouseReleased, char32_t unicode);
    void update(float dt);
    void render();
    void applyAudioSettings();

    // Recomputes board, side panel, button, and dialog geometry on startup or window resize.
    void updateLayout();
    void handleBoardClick(Point point);
    void playMove(const Move& move);
    void triggerAIMoveIfNeeded();

    // Action handlers invoked by side panel buttons and modal dialog confirmations.
    void onNewGame(const GameConfig& config);
    void onPass();
    void onUndo();
    void onRedo();
    void onReset();
    void onSaveGame(const std::filesystem::path& path);
    void onLoadGame(const std::filesystem::path& path);
    void onApplySettings(const Settings& settings);

    // Main render window and shared regular/semibold fonts used across all UI components.
    sf::RenderWindow window_;
    sf::Font fontRegular_;
    sf::Font fontSemiBold_;

    // Core subsystems: live game state, background AI player, user settings, and audio manager.
    Game game_;
    AIPlayer aiPlayer_;
    Settings settings_;
    audio::AudioManager audioManager_;

    // Board renderer and floating toast notification banner.
    BoardView boardView_;
    NotificationBanner banner_;

    // Active dialog; scoring review also accepts dead-group clicks on the board.
    DialogType activeDialog_ = DialogType::None;
    NewGameDialog newGameDialog_;
    SaveDialog saveDialog_;
    LoadDialog loadDialog_;
    SettingsDialog settingsDialog_;
    ScoringDialog scoringDialog_;

    // Nine right-hand side panel buttons (Pass + 4x2 grid including Exit).
    Button passButton_;
    Button undoButton_;
    Button redoButton_;
    Button resetButton_;
    Button newGameButton_;
    Button saveButton_;
    Button loadButton_;
    Button settingsButton_;
    Button exitButton_;

    // Side panel bounds and hovered board intersection for preview stones.
    sf::FloatRect sidePanelBounds_;
    std::optional<Point> hoverPoint_;
};
