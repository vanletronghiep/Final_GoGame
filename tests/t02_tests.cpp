//AI-assisted: see QAI05

#include "Paths.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const std::string& name, const std::string& detail = "") {
    ++g_checks;
    if (ok) {
        std::cout << "[PASS] " << name;
    } else {
        ++g_failures;
        std::cout << "[FAIL] " << name;
    }
    if (!detail.empty()) {
        std::cout << "  (" << detail << ")";
    }
    std::cout << '\n';
}

} // namespace

int main() {
    std::cout << "==========================================\n"
              << "T02 — Runtime Path Resolver Verification\n"
              << "==========================================\n";

    const fs::path root = dataRoot();
    check(fs::exists(root) && fs::is_directory(root), "dataRoot() exists and is a directory", root.string());
    check(root.is_absolute(), "dataRoot() is absolute");
    check(dataRoot() == root, "dataRoot() is stable across calls");

    const fs::path font = assetPath("fonts/Poppins-Regular.ttf");
    const fs::path music = assetPath("audio/music/zen_garden.wav");
    const fs::path sfx = assetPath("audio/themes/wooden/place.wav");
    check(fs::is_directory(root / "assets"), "assets/ directory exists under dataRoot()");
    check(fs::exists(font), "assetPath resolves Poppins-Regular.ttf", font.string());
    check(fs::exists(music), "assetPath resolves zen_garden.wav", music.string());
    check(fs::exists(sfx), "assetPath resolves wooden/place.wav", sfx.string());

    const fs::path saves = savesDirectory();
    check(saves == root / "saves", "savesDirectory() composes <dataRoot>/saves", saves.string());
    check(savesDirectory() == saves, "savesDirectory() is stable across calls");

    const fs::path settings = settingsFile();
    check(settings == root / "settings.cfg", "settingsFile() composes <dataRoot>/settings.cfg", settings.string());
    check(settings.filename() == "settings.cfg", "settingsFile() filename is settings.cfg");
    check(settingsFile() == settings, "settingsFile() is stable across calls");

    std::cout << ">>> T02 Verification: " << (g_checks - g_failures) << "/" << g_checks
              << (g_failures == 0 ? " checks PASSED <<<\n" : " checks FAILED <<<\n");
    return g_failures == 0 ? 0 : 1;
}
