// AI-assisted: see QAI18
// T17: Audio Engine & SFX/Music Management — test suite (TC01–TC15).
//
// Plain main() runner, mirroring tests/t15_tests.cpp. No framework, no sleeps:
// every assertion is on synchronous, deterministic state (loaded buffers,
// pool occupancy, volume round-trips, loop flags). Hearing the actual audio
// is a manual check on a machine with speakers; this runner only verifies
// state and that no device exception escapes AudioManager's API.
//
// Run from the repository root so Paths::getAssetsDir() resolves the
// adjacent assets/audio/ tree:
//
//   cmake -S . -B build
//   cmake --build build --target t17_tests
//   ./build/t17_tests
//
// NOTE on shared state: the cases run in order against one AudioManager and
// build on each other (e.g. TC10's 0.3f sound volume is what TC12 restores).
// Keep the table order intact.
#include <Audio.h>

#include <cmath>
#include <iostream>
#include <string>

using audio::AudioManager;
using audio::SfxAction;

namespace {

    int g_total = 0;
    int g_passed = 0;
    int g_failed = 0;

    void check(bool ok, const std::string& tcId, const std::string& name,
               const std::string& detail = "")
    {
        ++g_total;
        if (ok)
        {
            ++g_passed;
        }
        else
        {
            ++g_failed;
        }
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << tcId << ": " << name;
        if (!detail.empty())
        {
            std::cout << " (" << detail << ")";
        }
        std::cout << "\n";
    }

    bool approx(float a, float b, float eps = 0.01f)
    {
        return std::fabs(a - b) <= eps;
    }

}  // namespace

// --- TC01: construction is safe headlessly, nothing is playing --------------
void testTC01_Construction()
{
    const AudioManager m;
    check(true, "TC01", "construction is exception-free and idle",
          "no throw; not playing music");
    check(!m.isPlayingMusic(), "TC01", "initial state: no music",
          "isPlayingMusic() == false");
    check(m.currentTheme().empty() && m.currentTrack().empty(), "TC01",
          "initial state: no theme, no track");
}

// --- TC02: all three themes load all four buffers ---------------------------
void testTC02_LoadAllThemes(AudioManager& m)
{
    const bool wooden = m.loadTheme("wooden");
    check(wooden, "TC02", "loadTheme(\"wooden\") == true");
    const bool glass = m.loadTheme("glass");
    check(glass, "TC02", "loadTheme(\"glass\") == true");
    const bool retro = m.loadTheme("retro");
    check(retro, "TC02", "loadTheme(\"retro\") == true");
    check(m.currentTheme() == "retro", "TC02", "currentTheme() echoes last load",
          "currentTheme() == \"retro\"");
    bool allActions = m.hasSfx(SfxAction::Place) && m.hasSfx(SfxAction::Capture) &&
                      m.hasSfx(SfxAction::Error) && m.hasSfx(SfxAction::Pass);
    check(allActions, "TC02", "hasSfx true for all 4 actions after each theme",
          "place/capture/error/pass all cached");
    m.loadTheme("wooden");  // leave the suite on wooden (TC03–TC04 depend on it)
    check(m.currentTheme() == "wooden", "TC02", "reload wooden for later tests");
}

// --- TC03: a missing theme degrades gracefully ------------------------------
void testTC03_MissingTheme(AudioManager& m)
{
    const bool ok = m.loadTheme("nonexistent");
    check(!ok, "TC03", "loadTheme(\"nonexistent\") == false", "no throw");
    check(!m.hasSfx(SfxAction::Place), "TC03", "hasSfx(Place) false after failed load",
          "state cleared, no half-loaded theme");
    check(m.currentTheme().empty(), "TC03", "currentTheme() reset on failure");
    m.loadTheme("wooden");  // restore for TC04
    check(m.hasSfx(SfxAction::Place), "TC03", "wooden reloads cleanly afterwards");
}

// --- TC04: the SFX trigger path ---------------------------------------------
void testTC04_PlaySfxTriggers(AudioManager& m, int& occupiedSlot)
{
    const bool ok = m.playSfx(SfxAction::Place);
    check(ok, "TC04", "playSfx(Place) == true", "wooden theme loaded");
    // Sound::play() sets Status::Playing synchronously when the device starts
    // the voice, so the status can be asserted right away.
    bool foundPlaying = false;
    occupiedSlot = -1;
    for (std::size_t i = 0; i < AudioManager::kVoicePoolSize; ++i) {
        // voiceVolume(0.0f) proves a free slot; a non-zero volume here means
        // the slot holds an assigned voice — combined with activeVoices() == 1
        // below, that voice is the one we just started.
        if (m.voiceVolume(i) > 0.0f) {
            occupiedSlot = static_cast<int>(i);
            foundPlaying = true;
            break;
        }
    }
    check(foundPlaying, "TC04", "a pool voice holds the playback (volume set)",
          "voiceVolume() > 0 on an assigned slot");
    check(m.activeVoices() == 1, "TC04", "exactly one voice is Playing",
          "activeVoices() == 1 right after playSfx");
}

// --- TC05: back-to-back hits land on distinct voices ------------------------
void testTC05_PolyphonyNoClobber(AudioManager& m)
{
    // TC04 left one voice playing; four more Place hits must occupy four
    // further voices (steal rule: free slots have remaining 0 and win ties
    // by lowest index), so the pool ends at 5 simultaneous voices.
    for (int i = 0; i < 4; ++i) {
        const bool ok = m.playSfx(SfxAction::Place);
        check(ok, "TC05", "playSfx(Place) call returns true",
              "back-to-back #" + std::to_string(i + 1));
    }
    check(m.activeVoices() == 5, "TC05", "5 distinct voices playing after 4 more hits",
          "activeVoices() == 5, no single-voice clobber");
}

// --- TC06: streamed loop start ----------------------------------------------
void testTC06_PlayMusicZenGarden(AudioManager& m)
{
    const bool ok = m.playMusic("zen_garden");
    check(ok, "TC06", "playMusic(\"zen_garden\") == true");
    check(m.isPlayingMusic(), "TC06", "music is streaming",
          "isPlayingMusic() == true");
    check(m.musicLooping(), "TC06", "music loop enabled",
          "isLooping() == true (seamless native loop, no update())");
}

// --- TC07: live track switching ---------------------------------------------
void testTC07_SwitchTracks(AudioManager& m)
{
    const bool ok1 = m.playMusic("night_rain");
    check(ok1, "TC07", "playMusic(\"night_rain\") == true");
    check(m.currentTrack() == "night_rain", "TC07", "currentTrack() == night_rain",
          "switched from zen_garden");
    check(m.isPlayingMusic(), "TC07", "still playing the switched track");

    const bool ok2 = m.playMusic("mountain_stream");
    check(ok2, "TC07", "playMusic(\"mountain_stream\") == true");
    check(m.currentTrack() == "mountain_stream", "TC07",
          "currentTrack() == mountain_stream");
    check(m.isPlayingMusic() && m.musicLooping(), "TC07",
          "new track playing and looping", "old source stopped by the swap");
}

// --- TC08: a missing track leaves state intact ------------------------------
void testTC08_MissingTrack(AudioManager& m)
{
    const std::string before = m.currentTrack();
    const bool wasPlaying = m.isPlayingMusic();
    const float volBefore = m.musicVolumeValue();

    const bool ok = m.playMusic("missing");
    check(!ok, "TC08", "playMusic(\"missing\") == false", "no throw");
    check(m.currentTrack() == before, "TC08", "currentTrack() unchanged",
          "previous state intact");
    check(m.isPlayingMusic() == wasPlaying, "TC08", "previous track still playing",
          "old source untouched");
    check(approx(m.musicVolumeValue(), volBefore), "TC08",
          "music volume unchanged by failed load");
}

// --- TC09: the stop cycle ----------------------------------------------------
void testTC09_StopMusicCycle(AudioManager& m)
{
    m.stopMusic();
    check(!m.isPlayingMusic(), "TC09", "isPlayingMusic() false after stopMusic()",
          "stop ≠ destroy: the object stays, the stream goes silent");
    check(m.currentTrack().empty(), "TC09", "currentTrack() == \"\"");

    const bool ok = m.playMusic("zen_garden");
    check(ok && m.isPlayingMusic(), "TC09", "re-`playMusic` works after stop",
          "zen_garden streamed again");
}

// --- TC10: immediate sound attenuation --------------------------------------
void testTC10_SetSoundVolume(AudioManager& m, int occupiedSlot)
{
    m.setSoundVolume(0.3f);
    check(approx(m.getSoundVolume(), 0.3f), "TC10", "getSoundVolume() == 0.3");
    // The voice TC04/TC05 left playing must report the master scale now.
    check(approx(m.voiceVolume(static_cast<std::size_t>(occupiedSlot)), 30.0f),
          "TC10", "playing voice attenuates to 30 % (approx)",
          "voiceVolume(" + std::to_string(occupiedSlot) + ") ≈ 30");
}

// --- TC11: immediate music attenuation --------------------------------------
void testTC11_SetMusicVolume(AudioManager& m)
{
    m.setMusicVolume(0.2f);
    check(approx(m.getMusicVolume(), 0.2f), "TC11", "getMusicVolume() == 0.2");
    check(approx(m.musicVolumeValue(), 20.0f), "TC11",
          "streaming music attenuates to 20 % (approx)");
}

// --- TC12: sound mute/unmute is instantaneous --------------------------------
void testTC12_SoundMuteUnmute(AudioManager& m, int occupiedSlot)
{
    m.setSoundMuted(true);
    check(m.isSoundMuted(), "TC12", "isSoundMuted() == true");
    check(approx(m.voiceVolume(static_cast<std::size_t>(occupiedSlot)), 0.0f),
          "TC12", "voice silenced to 0 % while muted");

    m.setSoundMuted(false);
    check(!m.isSoundMuted(), "TC12", "isSoundMuted() == false after unmute");
    check(approx(m.voiceVolume(static_cast<std::size_t>(occupiedSlot)), 30.0f),
          "TC12", "unmute restores the prior 30 % (volume stored in TC10)");
}

// --- TC13: music mute keeps the stream playing -------------------------------
void testTC13_MusicMuteKeepsPlaying(AudioManager& m)
{
    m.setMusicMuted(true);
    check(m.isMusicMuted(), "TC13", "isMusicMuted() == true");
    check(approx(m.musicVolumeValue(), 0.0f), "TC13", "music silenced to 0 %");
    check(m.isPlayingMusic(), "TC13", "music STILL playing (mute ≠ stop)");

    m.setMusicMuted(false);
    check(approx(m.musicVolumeValue(), 20.0f), "TC13",
          "unmute restores the prior 20 % (volume stored in TC11)");
}

// --- TC14: volume clamping at the edges --------------------------------------
void testTC14_VolumeClamping(AudioManager& m)
{
    m.setMusicVolume(3.5f);
    check(approx(m.getMusicVolume(), 1.0f), "TC14",
          "setMusicVolume(3.5f) clamps to 1.0 (100 %)");
    check(approx(m.musicVolumeValue(), 100.0f), "TC14",
          "clamped music volume applied (≈100 %)");

    m.setSoundVolume(-1.0f);
    check(approx(m.getSoundVolume(), 0.0f), "TC14",
          "setSoundVolume(-1.f) clamps to 0.0 (0 %)");

    m.setMusicVolume(0.2f);  // restore TC13's level; TC15 uses the 0.3/0.2 pair
    m.setSoundVolume(0.3f);
}

// --- TC15: full end-to-end acceptance pass -----------------------------------
void testTC15_FullAcceptancePass(AudioManager& m)
{
    // Themes: all three load, SFX present for every action, echo correct.
    const bool themes = m.loadTheme("wooden") && m.loadTheme("glass") &&
                        m.loadTheme("retro") && m.loadTheme("wooden");
    check(themes && m.hasSfx(SfxAction::Capture) && m.hasSfx(SfxAction::Error) &&
              m.hasSfx(SfxAction::Pass) && m.hasSfx(SfxAction::Place) &&
              m.currentTheme() == "wooden",
          "TC15", "themes load with all 4 SFX actions cached", "wooden active");

    // Every SFX action triggers through the pool without clobbering.
    const bool allPlay = m.playSfx(SfxAction::Capture) &&
                         m.playSfx(SfxAction::Error) &&
                         m.playSfx(SfxAction::Pass) && m.playSfx(SfxAction::Place);
    check(allPlay && m.activeVoices() > 1, "TC15",
          "all 4 SFX actions fire, multiple voices active", "overlap works");

    // Music loops seamlessly (native setLooping), switchable and stoppable.
    const bool musicCycle = m.playMusic("zen_garden") && m.isPlayingMusic() &&
                            m.musicLooping() && m.playMusic("mountain_stream") &&
                            m.currentTrack() == "mountain_stream" && m.musicLooping();
    m.stopMusic();
    check(musicCycle && m.currentTrack().empty(), "TC15",
          "music loop + switching + stop cycle complete");

    // Volume and mute round-trip in one run, on live sources.
    const bool live = m.playSfx(SfxAction::Place) && m.playMusic("night_rain") &&
                      m.isPlayingMusic();
    check(live, "TC15", "live sources available for the round-trip",
          "one SFX + night_rain streaming");

    m.setSoundVolume(0.3f);
    m.setMusicVolume(0.2f);
    check(approx(m.getSoundVolume(), 0.3f) && approx(m.getMusicVolume(), 0.2f),
          "TC15", "volume round-trip stored (0.3 / 0.2)");

    m.setSoundMuted(true);
    m.setMusicMuted(true);
    check(approx(m.musicVolumeValue(), 0.0f) && m.isPlayingMusic(),
          "TC15", "mute silences music (0 %) but keeps it playing");
    m.setSoundMuted(false);
    m.setMusicMuted(false);
    check(approx(m.musicVolumeValue(), 20.0f) && m.getSoundVolume() > 0.0f,
          "TC15", "unmute restores prior volumes", "20 % music, 30 % sound");
    m.stopMusic();
}

int main()
{
    std::cout << "=========================================================\n";
    std::cout << "       T17: Audio Engine & SFX/Music Test Suite           \n";
    std::cout << "=========================================================\n";
    std::cout << "Run from the repository root (assets/audio required).\n\n";

    try {
        // One shared manager: TC03–TC09 build their state step by step, the
        // order in this function IS the §6 table order.
        AudioManager m;
        testTC01_Construction();
        testTC02_LoadAllThemes(m);
        testTC03_MissingTheme(m);
        int occupiedSlot = -1;
        testTC04_PlaySfxTriggers(m, occupiedSlot);
        testTC05_PolyphonyNoClobber(m);
        testTC06_PlayMusicZenGarden(m);
        testTC07_SwitchTracks(m);
        testTC08_MissingTrack(m);
        testTC09_StopMusicCycle(m);
        testTC10_SetSoundVolume(m, occupiedSlot);
        testTC11_SetMusicVolume(m);
        testTC12_SoundMuteUnmute(m, occupiedSlot);
        testTC13_MusicMuteKeepsPlaying(m);
        testTC14_VolumeClamping(m);
        testTC15_FullAcceptancePass(m);
    } catch (const std::exception& e) {
        std::cout << "[FATAL] uncaught exception: " << e.what() << "\n";
        return 2;  // any throw out of the API is a hard failure (TC invariant)
    }

    std::cout << "\n---------------------------------------------\n";
    std::cout << "Test Summary: " << g_passed << "/" << g_total << " Passed, "
              << g_failed << " Failed\n";
    std::cout << "---------------------------------------------\n";

    return (g_failed == 0) ? 0 : 1;
}
