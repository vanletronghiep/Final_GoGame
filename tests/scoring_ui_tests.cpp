#include "UI.h"
#include "Paths.h"
#include "SaveManager.h"

#include <chrono>
#include <filesystem>
#include <iostream>

namespace {
int failures = 0;
void check(bool ok, const std::string& message) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << message << std::endl;
    failures += ok ? 0 : 1;
}
}

struct ScoringUITestAccess {
    static void click(UI& ui, sf::Vector2f point) {
        ui.handleInput(point, true, false, 0);
        ui.handleInput(point, false, true, 0);
    }

    static void scoringGame(UI& ui, int size) {
        ui.onNewGame(GameConfig{size});
        ui.playMove(Move::place({4, 4}));
        ui.playMove(Move::place({0, 0}));
        ui.playMove(Move::place({4, 5}));
        ui.onPass();
        ui.onPass();
        check(ui.game_.phase() == Phase::Scoring && ui.activeDialog_ == DialogType::Scoring,
              "Two passes open scoring review");
    }

    static void checkLoadPages(UI& ui) {
        namespace fs = std::filesystem;
        auto& dialog = ui.loadDialog_;
        auto clickDialog = [&](sf::Vector2f point) {
            bool closed = false;
            dialog.handleEvent(point, true, false, closed);
            return dialog.handleEvent(point, false, true, closed);
        };
        const auto dir = savesDirectory();
        fs::create_directories(dir);
        for (int i = 0; i < 13; ++i) {
            fs::remove(dir / ("page-fixture-" + std::to_string(i) + ".gosave"));
        }
        dialog.show();
        check(!clickDialog({710, 555}), "Empty load dialog has no selectable save");

        const auto newest = fs::file_time_type::clock::now();
        for (int i = 0; i < 13; ++i) {
            const auto path = dir / ("page-fixture-" + std::to_string(i) + ".gosave");
            std::string error;
            if (!SaveManager::saveToFile(Game(GameConfig{9}), path, error)) {
                throw std::runtime_error(error);
            }
            fs::last_write_time(path, newest - std::chrono::seconds(i));
            if (i == 0) {
                dialog.show();
                check(clickDialog({710, 555}) == path, "Load immediately enables after writing the first save");
            }
        }
        dialog.show();
        clickDialog({382, 515}); // Already on the first page.
        check(clickDialog({710, 555}) == dir / "page-fixture-0.gosave", "Previous cannot go below page one");
        clickDialog({798, 515});
        clickDialog({586, 480}); // Last row of page two.
        check(clickDialog({710, 555}) == dir / "page-fixture-11.gosave", "Page two can select and load its last row");
        clickDialog({798, 515});
        clickDialog({798, 515}); // Already on the last page.
        check(clickDialog({710, 555}) == dir / "page-fixture-12.gosave", "Partial last page loads its only file");
        clickDialog({382, 515});
        check(clickDialog({710, 555}) == dir / "page-fixture-6.gosave", "Previous selects the first row of page two");
        dialog.show();
        check(clickDialog({710, 555}) == dir / "page-fixture-0.gosave", "Reopening resets the page and selection");
    }

    static void run() {
        UI ui;
        ui.window_.setVisible(false);
        checkLoadPages(ui);
        for (const sf::Vector2u size : {sf::Vector2u{800, 600}, {1180, 820}, {1440, 900}}) {
            ui.window_.setSize(size);
            ui.window_.setView(sf::View(sf::FloatRect({0, 0}, sf::Vector2f(size))));
            for (int boardSize : {9, 13, 19}) {
                scoringGame(ui, boardSize);
                const auto hash = ui.game_.board().hash();
                const auto moves = ui.game_.moves();
                const auto before = ui.game_.score();
                const auto point = ui.boardView_.pointToScreen({4, 4});
                click(ui, point);
                check(ui.game_.isDead({4, 4}) && ui.game_.isDead({4, 5}),
                      "Scoring click marks the connected group dead");
                check(ui.game_.score().blackStones == before.blackStones - 2,
                      "Score updates immediately after marking dead stones");
                check(ui.game_.board().hash() == hash && ui.game_.moves() == moves,
                      "Marking dead stones does not play or remove board stones");
                click(ui, point);
                check(!ui.game_.isDead({4, 4}) && !ui.game_.isDead({4, 5}) &&
                      ui.game_.score().blackTotal == before.blackTotal,
                      "Second click restores the group and score");
                click(ui, ui.boardView_.pointToScreen({2, 2}));
                check(ui.game_.board().hash() == hash && ui.game_.moves() == moves,
                      "Empty-point click in scoring does not place a stone");

                // Rendering only the review layer must leave every board pixel intact.
                sf::RenderTexture image(size);
                const sf::Color boardColor(175, 125, 70);
                image.clear(boardColor);
                ui.scoringDialog_.render(image, ui.game_);
                image.display();
                const auto pixels = image.getTexture().copyToImage();
                bool clearBoard = true;
                const auto bounds = ui.boardView_.getBounds();
                for (unsigned y = static_cast<unsigned>(bounds.position.y); clearBoard &&
                     y < static_cast<unsigned>(bounds.position.y + bounds.size.y); ++y) {
                    for (unsigned x = static_cast<unsigned>(bounds.position.x);
                         x < static_cast<unsigned>(bounds.position.x + bounds.size.x); ++x) {
                        if (pixels.getPixel({x, y}) != boardColor) { clearBoard = false; break; }
                    }
                }
                check(clearBoard, "Scoring panel neither covers nor dims the board");
                if (boardSize == 9) {
                    sf::RenderTexture frame(size);
                    frame.clear(sf::Color(18, 22, 28));
                    ui.boardView_.render(frame, ui.game_, ui.settings_, std::nullopt);
                    ui.scoringDialog_.render(frame, ui.game_);
                    frame.display();
                    check(frame.getTexture().copyToImage().saveToFile(
                        "scoring-" + std::to_string(size.x) + ".png"), "Saved scoring screenshot");
                }
            }
        }

        ui.window_.setSize({1180, 820});
        ui.window_.setView(sf::View(sf::FloatRect({0, 0}, {1180, 820})));
        scoringGame(ui, 9);
        const float x = ui.sidePanelBounds_.position.x + ui.sidePanelBounds_.size.x / 2;
        click(ui, {x, 330});
        check(ui.game_.phase() == Phase::Playing && ui.activeDialog_ == DialogType::None &&
              ui.game_.position().consecutivePasses() == 0, "Resume clears scoring and pass count");

        scoringGame(ui, 9);
        click(ui, ui.boardView_.pointToScreen({4, 4}));
        const auto acceptedTotal = ui.game_.score().blackTotal;
        click(ui, {x, 378});
        check(ui.game_.phase() == Phase::Finished && ui.activeDialog_ == DialogType::Scoring,
              "Accept Score opens the final result");
        ui.game_.acceptScore(); // Keep the Cancel regression reachable on the old implementation too.
        click(ui, ui.boardView_.pointToScreen({4, 4}));
        check(ui.game_.isDead({4, 4}) && ui.game_.score().blackTotal == acceptedTotal &&
              ui.game_.phase() == Phase::Finished,
              "Finished board rejects dead-group edits");
        click(ui, {x, 330});
        check(ui.activeDialog_ == DialogType::NewGame, "Final result opens New Game");
        ui.activeDialog_ = DialogType::NewGame;
        ui.newGameDialog_.show(ui.game_.config());
        click(ui, {440, 570});
        check(ui.activeDialog_ == DialogType::Scoring && ui.game_.phase() == Phase::Finished &&
              ui.game_.isDead({4, 4}) && ui.game_.score().blackTotal == acceptedTotal,
              "New Game Cancel restores the final result");
        click(ui, {x, 330});
        click(ui, {750, 570});
        check(ui.game_.phase() == Phase::Playing && ui.activeDialog_ == DialogType::None &&
              ui.game_.moves().empty(), "New Game Start replaces the finished game");

        scoringGame(ui, 9);
        ui.activeDialog_ = DialogType::NewGame;
        ui.newGameDialog_.show(ui.game_.config());
        const auto hash = ui.game_.board().hash();
        click(ui, ui.boardView_.pointToScreen({4, 4}));
        check(!ui.game_.isDead({4, 4}) && ui.game_.board().hash() == hash,
              "Other modal dialogs still block board clicks");
        click(ui, {440, 570});
        check(ui.activeDialog_ == DialogType::Scoring && ui.game_.phase() == Phase::Scoring,
              "Cancel during scoring restores the review");

        click(ui, ui.boardView_.pointToScreen({4, 4}));
        ui.window_.setSize({800, 600});
        ui.updateLayout();
        check(ui.game_.isDead({4, 4}) && ui.activeDialog_ == DialogType::Scoring,
              "Resizing preserves the dead-group selection and scoring review");
        ui.onSaveGame("scoring.gosave");
        ui.onNewGame(GameConfig{9});
        ui.onLoadGame("scoring.gosave");
        check(ui.game_.phase() == Phase::Scoring && ui.activeDialog_ == DialogType::Scoring &&
              ui.game_.isDead({4, 4}), "Loading a scoring save restores the editable review");
        click(ui, ui.boardView_.pointToScreen({4, 4}));
        check(!ui.game_.isDead({4, 4}), "Loaded scoring board accepts dead-group edits");
        const float smallX = ui.sidePanelBounds_.position.x + ui.sidePanelBounds_.size.x / 2;
        click(ui, {smallX, 378});
        ui.onSaveGame("finished.gosave");
        ui.onNewGame(GameConfig{9});
        ui.onLoadGame("finished.gosave");
        check(ui.game_.phase() == Phase::Finished && ui.activeDialog_ == DialogType::Scoring,
              "Loading a finished save restores the final result");

        ui.onNewGame(GameConfig{9});
        ui.activeDialog_ = DialogType::NewGame;
        ui.newGameDialog_.show(ui.game_.config());
        click(ui, {250, 460});
        check(ui.game_.phase() == Phase::Playing && ui.activeDialog_ == DialogType::None,
              "Cancel during play returns to the board without opening scoring");

        GameConfig aiConfig{9};
        aiConfig.mode = GameMode::PlayerVsAI;
        aiConfig.humanColor = Stone::White;
        aiConfig.difficulty = Difficulty::Easy;
        ui.game_ = Game(aiConfig);
        ui.game_.play(Move::pass()); // AI passes first; human's second pass ends play.
        ui.playMove(Move::pass());
        click(ui, {smallX, 330});
        check(ui.game_.phase() == Phase::Playing && ui.game_.isAITurn() && ui.aiPlayer_.isThinking(),
              "Resume restarts AI when the next turn belongs to AI");
        ui.aiPlayer_.cancel();
    }
};

int main() {
    // Isolate settings, saves and screenshots from the user's real game data.
    const auto sandbox = std::filesystem::current_path() / "scoring-ui-sandbox";
    std::filesystem::create_directories(sandbox / "assets");
    std::filesystem::copy(std::filesystem::path(GO_TEST_SOURCE_DIR) / "assets", sandbox / "assets",
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
    std::filesystem::current_path(sandbox);
    ScoringUITestAccess::run();
    std::cout << "Failures: " << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
