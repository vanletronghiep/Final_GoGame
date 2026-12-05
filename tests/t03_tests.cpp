#include "Settings.h"

#include <cassert>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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

bool approxEqual(float a, float b, float epsilon = 0.001f)
{
    return std::fabs(a - b) <= epsilon;
}

fs::path getTestSandboxDir()
{
    const fs::path sandbox = fs::current_path() / "build" / "test_sandbox_t03";
    fs::create_directories(sandbox);
    return sandbox;
}

void writeTextFile(const fs::path& filePath, const std::string& content)
{
    std::ofstream file(filePath, std::ios::trunc);
    file << content;
}

// TC01: Default Fallback on Missing File
void testTC01_MissingFileFallback(const fs::path& sandbox)
{
    const fs::path missingPath = sandbox / "non_existent_settings.cfg";
    if (fs::exists(missingPath)) {
        fs::remove(missingPath);
    }

    try {
        const Settings s = loadSettings(missingPath);
        const bool ok = (s.boardTheme == 0) &&
                        (s.stoneStyle == 0) &&
                        (s.soundEnabled == true) &&
                        (s.soundTheme == 0) &&
                        approxEqual(s.soundVolume, 0.7f) &&
                        (s.musicEnabled == true) &&
                        (s.musicTrack == 0) &&
                        approxEqual(s.musicVolume, 0.35f) &&
                        (s.showCoordinates == true);
        check(ok, "TC01", "Default Fallback on Missing File",
              ok ? "Default values safely returned" : "Default values mismatched");
    } catch (const std::exception& e) {
        check(false, "TC01", "Default Fallback on Missing File", std::string("Unexpected exception: ") + e.what());
    }
}

// TC02: Complete Save and Load Round-Trip
void testTC02_SaveLoadRoundTrip(const fs::path& sandbox)
{
    const fs::path cfgPath = sandbox / "roundtrip.cfg";
    Settings original;
    original.boardTheme = 2;
    original.stoneStyle = 1;
    original.soundEnabled = false;
    original.soundTheme = 2;
    original.soundVolume = 0.5f;
    original.musicEnabled = false;
    original.musicTrack = 1;
    original.musicVolume = 0.85f;
    original.showCoordinates = false;

    const bool saved = saveSettings(original, cfgPath);
    if (!saved) {
        check(false, "TC02", "Complete Save and Load Round-Trip", "saveSettings returned false");
        return;
    }

    try {
        const Settings loaded = loadSettings(cfgPath);
        const bool ok = (loaded.boardTheme == original.boardTheme) &&
                        (loaded.stoneStyle == original.stoneStyle) &&
                        (loaded.soundEnabled == original.soundEnabled) &&
                        (loaded.soundTheme == original.soundTheme) &&
                        approxEqual(loaded.soundVolume, original.soundVolume) &&
                        (loaded.musicEnabled == original.musicEnabled) &&
                        (loaded.musicTrack == original.musicTrack) &&
                        approxEqual(loaded.musicVolume, original.musicVolume) &&
                        (loaded.showCoordinates == original.showCoordinates);
        check(ok, "TC02", "Complete Save and Load Round-Trip",
              ok ? "Round-trip exact match" : "Deserialized fields differed from original");
    } catch (const std::exception& e) {
        check(false, "TC02", "Complete Save and Load Round-Trip", std::string("Unexpected exception: ") + e.what());
    }
}

// TC03: Empty Configuration File Handling
void testTC03_EmptyFile(const fs::path& sandbox)
{
    const fs::path emptyPath = sandbox / "empty.cfg";
    writeTextFile(emptyPath, "");

    try {
        const Settings s = loadSettings(emptyPath);
        const bool ok = (s.boardTheme == 0) &&
                        (s.stoneStyle == 0) &&
                        approxEqual(s.soundVolume, 0.7f) &&
                        approxEqual(s.musicVolume, 0.35f);
        check(ok, "TC03", "Empty Configuration File Handling",
              ok ? "Empty file defaults preserved" : "Empty file corrupted defaults");
    } catch (const std::exception& e) {
        check(false, "TC03", "Empty Configuration File Handling", std::string("Unexpected exception: ") + e.what());
    }
}

// TC04: Corrupted Lines without Delimiter
void testTC04_MalformedLinesWithoutDelimiter(const fs::path& sandbox)
{
    const fs::path malformedPath = sandbox / "malformed.cfg";
    const std::string content =
        "# Comment header without delimiter\n"
        "corrupted_raw_text_line\n"
        "board_theme=3\n"
        "another invalid line !!!\n";
    writeTextFile(malformedPath, content);

    try {
        const Settings s = loadSettings(malformedPath);
        const bool ok = (s.boardTheme == 3) &&
                        (s.stoneStyle == 0) &&
                        approxEqual(s.soundVolume, 0.7f);
        check(ok, "TC04", "Corrupted Lines without Delimiter",
              ok ? "Malformed lines skipped, valid keys parsed" : "Failed to parse valid keys or handle noise");
    } catch (const std::exception& e) {
        check(false, "TC04", "Corrupted Lines without Delimiter", std::string("Unexpected exception: ") + e.what());
    }
}

// TC05: Empty Value After Key (Exception Safety)
void testTC05_EmptyValueAfterKey(const fs::path& sandbox)
{
    const fs::path path = sandbox / "empty_value.cfg";
    const std::string content =
        "board_theme=\n"
        "sound_volume=\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const bool ok = (s.boardTheme == 0) && approxEqual(s.soundVolume, 0.7f);
        check(ok, "TC05", "Empty Value After Key (Exception Safety)",
              ok ? "Safely handled empty value without crash" : "Default value altered");
    } catch (const std::exception& e) {
        check(false, "TC05", "Empty Value After Key (Exception Safety)",
              std::string("CRASH/EXCEPTION: ") + e.what() + " (std::stoi/std::stof on empty string)");
    }
}

// TC06: Non-Numeric String Values (Exception Safety)
void testTC06_NonNumericStringValue(const fs::path& sandbox)
{
    const fs::path path = sandbox / "invalid_strings.cfg";
    const std::string content =
        "board_theme=dark_wood\n"
        "sound_volume=very_loud\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const bool ok = (s.boardTheme == 0) && approxEqual(s.soundVolume, 0.7f);
        check(ok, "TC06", "Non-Numeric String Values (Exception Safety)",
              ok ? "Safely ignored non-numeric string values" : "Default value altered");
    } catch (const std::exception& e) {
        check(false, "TC06", "Non-Numeric String Values (Exception Safety)",
              std::string("CRASH/EXCEPTION: ") + e.what() + " (std::stoi/std::stof on non-numeric string)");
    }
}

// TC07: Upper Out-of-Bounds Index Clamping
void testTC07_UpperBoundIndexClamping(const fs::path& sandbox)
{
    const fs::path path = sandbox / "upper_bounds.cfg";
    const std::string content =
        "board_theme=999\n"
        "stone_style=50\n"
        "sound_theme=88\n"
        "music_track=100\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const int maxBoardTheme = static_cast<int>(boardThemeNames().size()) - 1;
        const int maxStoneStyle = static_cast<int>(stoneStyleNames().size()) - 1;
        const int maxSoundTheme = static_cast<int>(soundThemeNames().size()) - 1;
        const int maxMusicTrack = static_cast<int>(musicTrackNames().size()) - 1;

        const bool ok = (s.boardTheme == maxBoardTheme) &&
                        (s.stoneStyle == maxStoneStyle) &&
                        (s.soundTheme == maxSoundTheme) &&
                        (s.musicTrack == maxMusicTrack);
        std::string detail;
        if (!ok) {
            detail = "Indices not clamped: boardTheme=" + std::to_string(s.boardTheme) +
                     " (expected " + std::to_string(maxBoardTheme) + ")";
        } else {
            detail = "Indices clamped to options.size() - 1";
        }
        check(ok, "TC07", "Upper Out-of-Bounds Index Clamping", detail);
    } catch (const std::exception& e) {
        check(false, "TC07", "Upper Out-of-Bounds Index Clamping", std::string("Unexpected exception: ") + e.what());
    }
}

// TC08: Negative Index Clamping
void testTC08_NegativeIndexClamping(const fs::path& sandbox)
{
    const fs::path path = sandbox / "negative_bounds.cfg";
    const std::string content =
        "board_theme=-10\n"
        "stone_style=-1\n"
        "sound_theme=-5\n"
        "music_track=-99\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const bool ok = (s.boardTheme == 0) &&
                        (s.stoneStyle == 0) &&
                        (s.soundTheme == 0) &&
                        (s.musicTrack == 0);
        std::string detail;
        if (!ok) {
            detail = "Negative indices not clamped: boardTheme=" + std::to_string(s.boardTheme);
        } else {
            detail = "Negative indices safely clamped to 0";
        }
        check(ok, "TC08", "Negative Index Clamping", detail);
    } catch (const std::exception& e) {
        check(false, "TC08", "Negative Index Clamping", std::string("Unexpected exception: ") + e.what());
    }
}

// TC09: Volume Range Clamping [0.0f, 1.0f]
void testTC09_VolumeRangeClamping(const fs::path& sandbox)
{
    const fs::path path = sandbox / "volume_clamping.cfg";
    const std::string content =
        "sound_volume=2.75\n"
        "music_volume=-0.5\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const bool ok = approxEqual(s.soundVolume, 1.0f) && approxEqual(s.musicVolume, 0.0f);
        std::string detail;
        if (!ok) {
            detail = "Volumes not clamped to [0.0, 1.0]: soundVolume=" + std::to_string(s.soundVolume) +
                     ", musicVolume=" + std::to_string(s.musicVolume);
        } else {
            detail = "Volumes clamped to [0.0, 1.0]";
        }
        check(ok, "TC09", "Volume Range Clamping [0.0, 1.0]", detail);
    } catch (const std::exception& e) {
        check(false, "TC09", "Volume Range Clamping [0.0, 1.0]", std::string("Unexpected exception: ") + e.what());
    }
}

// TC10: Unrecognized Keys and Partial Configuration
void testTC10_UnrecognizedKeysAndPartialConfig(const fs::path& sandbox)
{
    const fs::path path = sandbox / "partial_unknown.cfg";
    const std::string content =
        "window_width=1920\n"
        "fullscreen=true\n"
        "show_coordinates=0\n"
        "unknown_flag_xyz=999\n";
    writeTextFile(path, content);

    try {
        const Settings s = loadSettings(path);
        const bool ok = (s.showCoordinates == false) &&
                        (s.boardTheme == 0) &&
                        approxEqual(s.soundVolume, 0.7f);
        check(ok, "TC10", "Unrecognized Keys and Partial Configuration",
              ok ? "Unknown keys safely ignored, recognized key parsed" : "Failed handling unknown keys");
    } catch (const std::exception& e) {
        check(false, "TC10", "Unrecognized Keys and Partial Configuration", std::string("Unexpected exception: ") + e.what());
    }
}

// TC11: Options Metadata Integrity
void testTC11_OptionsMetadataIntegrity()
{
    const auto& boardThemes = boardThemeNames();
    const auto& stoneStyles = stoneStyleNames();
    const auto& soundThemes = soundThemeNames();
    const auto& musicTracks = musicTrackNames();

    const bool sizesOk = (boardThemes.size() == 5) &&
                         (stoneStyles.size() == 3) &&
                         (soundThemes.size() == 3) &&
                         (musicTracks.size() == 3);
    const bool namesOk = (!boardThemes.empty() && boardThemes[0] == "Kaya Wood") &&
                         (!stoneStyles.empty() && stoneStyles[0] == "Classic") &&
                         (!soundThemes.empty() && soundThemes[0] == "wooden") &&
                         (!musicTracks.empty() && musicTracks[0] == "zen_garden");

    const bool ok = sizesOk && namesOk;
    check(ok, "TC11", "Options Metadata Integrity",
          ok ? "All option vectors contain expected sizes and names" : "Option vector content mismatch");
}

// TC12: Save Failure Handling on Invalid Destination Path
void testTC12_SaveFailureHandling()
{
    // Try saving to an impossible nested directory on Windows
    const fs::path impossiblePath = fs::path("Z:") / "non_existent_folder_abc_123" / "nested" / "settings.cfg";
    Settings settings;
    const bool result = saveSettings(settings, impossiblePath);
    check(result == false, "TC12", "Save Failure Handling on Invalid Destination Path",
          (result == false) ? "saveSettings correctly returned false" : "saveSettings unexpectedly returned true");
}

} // namespace

int main()
{
    std::cout << "=========================================================\n";
    std::cout << "       T03: User Settings & Persistence Test Suite       \n";
    std::cout << "=========================================================\n\n";

    const fs::path sandbox = getTestSandboxDir();

    testTC01_MissingFileFallback(sandbox);
    testTC02_SaveLoadRoundTrip(sandbox);
    testTC03_EmptyFile(sandbox);
    testTC04_MalformedLinesWithoutDelimiter(sandbox);
    testTC05_EmptyValueAfterKey(sandbox);
    testTC06_NonNumericStringValue(sandbox);
    testTC07_UpperBoundIndexClamping(sandbox);
    testTC08_NegativeIndexClamping(sandbox);
    testTC09_VolumeRangeClamping(sandbox);
    testTC10_UnrecognizedKeysAndPartialConfig(sandbox);
    testTC11_OptionsMetadataIntegrity();
    testTC12_SaveFailureHandling();

    // Clean up temporary test files
    try {
        fs::remove_all(sandbox);
    } catch (...) {
        // Ignore sandbox cleanup errors
    }

    std::cout << "\n---------------------------------------------------------\n";
    std::cout << "Test Summary: " << g_passedTests << "/" << g_totalTests << " Passed, "
              << g_failedTests << " Failed\n";
    std::cout << "---------------------------------------------------------\n";

    return (g_failedTests == 0) ? 0 : 1;
}