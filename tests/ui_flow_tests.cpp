// AI-assisted: see AI111 in markdown/AI_Usage.md
#include "Screens.h"
#include "Paths.h"
#include "SaveManager.h"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
int failures = 0;

void check(bool passed, const std::string& name)
{
    std::cout << (passed ? "[PASS] " : "[FAIL] ") << name << '\n';
    if (!passed) ++failures;
}
}

int main(int argc, char** argv)
{
    sf::Font font;
    if (!font.openFromFile(assetPath("fonts/Poppins-Regular.ttf"))) return 1;
    const sf::Vector2u size{1180, 820};
    sf::RenderTexture target(size);
    const std::string mode = argc > 1 ? argv[1] : "";
    const std::filesystem::path snapshots = "build-current/ui-baseline";

    // --record is run before a refactor; --compare checks the same pixels afterwards.
    auto snapshot = [&](const std::string& name, const auto& draw) {
        target.clear(sf::Color(18, 22, 28));
        draw();
        target.display();
        const sf::Image actual = target.getTexture().copyToImage();
        if (mode == "--record") {
            std::filesystem::create_directories(snapshots);
            check(actual.saveToFile(snapshots / (name + ".png")), name + " baseline recorded");
        } else if (mode == "--compare") {
            sf::Image expected;
            const bool loaded = expected.loadFromFile(snapshots / (name + ".png"));
            const std::size_t bytes = static_cast<std::size_t>(size.x) * size.y * 4;
            check(loaded && expected.getSize() == size &&
                std::equal(actual.getPixelsPtr(), actual.getPixelsPtr() + bytes, expected.getPixelsPtr()),
                name + " matches original pixels");
        }
    };

    NewGameDialog newGame(font);
    newGame.updateLayout(size);
    GameConfig config;
    newGame.show(config);
    snapshot("new-pvp", [&] { newGame.render(target, size); });
    config.mode = GameMode::PlayerVsAI;
    newGame.show(config);
    snapshot("new-ai", [&] { newGame.render(target, size); });

    SettingsDialog settings(font);
    settings.updateLayout(size);
    Settings original;
    settings.show(original);
    snapshot("settings", [&] { settings.render(target, size); });

    SaveDialog save(font);
    save.updateLayout(size);
    save.show("my_game");
    snapshot("save", [&] { save.render(target, size); });

    LoadDialog load(font);
    load.updateLayout(size);
    load.show();
    snapshot("load", [&] { load.render(target, size); });

    Game game(GameConfig{9});
    game.play(Move::pass());
    game.play(Move::pass());
    ScoringDialog scoring(font);
    const float panelW = std::clamp(size.x * 0.28f, 290.0f, 360.0f);
    scoring.updateLayout(sf::FloatRect({size.x - panelW, 0}, {panelW, static_cast<float>(size.y)}));
    snapshot("scoring", [&] { scoring.render(target, game); });
    game.acceptScore();
    snapshot("finished", [&] { scoring.render(target, game); });

    bool closed = false;
    newGame.handleEvent({750, 570}, true, false, closed);
    const auto chosen = newGame.handleEvent({750, 570}, false, true, closed);
    check(chosen && chosen->mode == config.mode && chosen->difficulty == config.difficulty && closed,
        "New Game confirms selected mode and difficulty on release");
    for (const int boardSize : {9, 13, 19}) {
        config.boardSize = boardSize;
        config.humanColor = Stone::White;
        config.difficulty = Difficulty::Hard;
        newGame.show(config);
        closed = false;
        newGame.handleEvent({750, 570}, true, false, closed);
        const auto result = newGame.handleEvent({750, 570}, false, true, closed);
        check(result && result->boardSize == boardSize && result->humanColor == Stone::White &&
            result->difficulty == Difficulty::Hard && closed, "New Game preserves size " + std::to_string(boardSize));
    }

    // A change in the dialog must not modify the caller's live settings.
    closed = false;
    settings.handleEvent({340, 325}, false, true, closed);
    settings.handleEvent({450, 650}, true, false, closed);
    const auto cancelled = settings.handleEvent({450, 650}, false, true, closed);
    check(!cancelled && closed && original.soundEnabled, "Cancel discards settings draft");
    settings.show(original);
    closed = false;
    settings.handleEvent({340, 325}, false, true, closed);
    settings.handleEvent({700, 650}, true, false, closed);
    const auto applied = settings.handleEvent({700, 650}, false, true, closed);
    check(applied && !applied->soundEnabled && closed, "Apply returns edited settings");

    Settings custom;
    custom.boardTheme = 4;
    custom.stoneStyle = 2;
    custom.soundEnabled = false;
    custom.soundTheme = 2;
    custom.soundVolume = 0.25f;
    custom.musicEnabled = false;
    custom.musicTrack = 2;
    custom.musicVolume = 0.75f;
    custom.showCoordinates = false;
    settings.show(custom);
    closed = false;
    settings.handleEvent({700, 650}, true, false, closed);
    const auto unchanged = settings.handleEvent({700, 650}, false, true, closed);
    check(unchanged && unchanged->boardTheme == 4 && unchanged->stoneStyle == 2 &&
        !unchanged->soundEnabled && unchanged->soundTheme == 2 && unchanged->soundVolume == 0.25f &&
        !unchanged->musicEnabled && unchanged->musicTrack == 2 && unchanged->musicVolume == 0.75f &&
        !unchanged->showCoordinates, "Apply preserves all nine settings fields");

    save.show("a / bad name");
    closed = false;
    save.handleEvent({700, 470}, true, false, 0, closed);
    const auto saved = save.handleEvent({700, 470}, false, true, 0, closed);
    check(saved && *saved == savesDirectory() / "a__bad_name.gosave" && closed,
        "Save returns the sanitized file path");

    closed = false;
    save.handleEvent({440, 470}, true, false, 0, closed);
    check(!save.handleEvent({440, 470}, false, true, 0, closed) && closed, "Save Cancel returns no path");

    const float scoringX = size.x - panelW / 2;
    check(scoring.handleEvent({scoringX, 330}, true, false, Phase::Scoring) == ScoringDialogAction::None,
        "Scoring does not resume on press alone");
    check(scoring.handleEvent({scoringX, 330}, false, true, Phase::Scoring) == ScoringDialogAction::Resume,
        "Scoring Resume returns an action");
    scoring.handleEvent({scoringX, 378}, true, false, Phase::Scoring);
    check(scoring.handleEvent({scoringX, 378}, false, true, Phase::Scoring) == ScoringDialogAction::Accept,
        "Scoring Accept returns an action");
    scoring.handleEvent({scoringX, 330}, true, false, Phase::Finished);
    check(scoring.handleEvent({scoringX, 330}, false, true, Phase::Finished) == ScoringDialogAction::NewGame,
        "Finished game offers New Game");

    // The save format and restored undo/redo history must survive the UI refactor.
    Game played(GameConfig{9});
    played.play(Move::place({0, 0}));
    played.play(Move::place({1, 0}));
    played.undo();
    const auto restored = SaveManager::deserialize(SaveManager::serialize(played));
    check(restored.game && SaveManager::serialize(*restored.game) == SaveManager::serialize(played),
        "Save round trip preserves position and redo history");
    check(!SaveManager::deserialize("invalid save").game, "Invalid save is rejected");

    TextInput input("", {{0, 0}, {200, 40}}, font);
    input.handleEvent({10, 10}, true, 0);
    for (const char32_t letter : U"Go") {
        input.handleEvent({10, 10}, false, letter);
    }
    check(input.getText() == "Go", "Text input keeps consecutive characters");
    input.handleEvent({10, 10}, false, 8);
    check(input.getText() == "G", "Text input handles backspace");
    input.handleEvent({300, 10}, true, 0);
    input.handleEvent({300, 10}, false, U'x');
    check(input.getText() == "G", "Unfocused text input ignores characters");

    Button button("Test", {{0, 0}, {100, 40}}, font);
    check(!button.handleEvent({10, 10}, false, true), "Release without press does not click");
    button.handleEvent({10, 10}, true, false);
    check(!button.handleEvent({150, 10}, false, true), "Release outside cancels a click");
    button.setEnabled(false);
    button.handleEvent({10, 10}, true, false);
    check(!button.handleEvent({10, 10}, false, true), "Disabled button cannot click");

    std::cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
