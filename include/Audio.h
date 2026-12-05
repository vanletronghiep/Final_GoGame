// AI-assisted: see QAI15
// BUG B1 FIX: The pre-3.x design kept an empty AudioManager::update() tick hook
// that re-seeked the music stream at its end. That hack is gone for good in
// SFML 3.0.2: SoundStream::setLooping(true) (inherited by Music) makes the
// stream loop natively and seamlessly at the seam because Music's internal
// loopSpan defaults to the whole file, so onLoop() rewinds it automatically.
// No per-frame re-seek, timer, or polling update() exists here by design.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>

#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

namespace audio {

// One-to-one with the <action>.wav files in each SFX theme folder.
enum class SfxAction { Place, Capture, Error, Pass };

// Self-contained SFX + ambient-music player (presentation layer only).
//  - SFX: 8-voice polyphonic pool over theme-cached SoundBuffers.
//  - Music: streamed sf::Music, seamless loop via SoundStream::setLooping(true)
//    (SFML 3.0.2 — the whole-file loop is native; no per-frame re-seek hook,
//    see the BUG B1 FIX comment at the top of Audio.cpp).
//  - Volume/mute: stored master values on the 0.0f..1.0f scale (mapped to
//    SFML's 0-100% scale), applied immediately to all relevant sources.
//  - No exceptions are thrown out of this class; failures return false and
//    print a single std::cout diagnostic line.
class AudioManager {
public:
    static constexpr std::size_t kVoicePoolSize = 8;

    AudioManager();
    ~AudioManager();

    // --- SFX themes (assets/audio/themes/<theme>/<action>.wav) ---
    bool loadTheme(const std::string& theme);  // reload the 4 buffers; false = partial/failed
    const std::string& currentTheme() const;
    bool playSfx(SfxAction action);  // polyphonic; steals the most-exhausted voice
    bool hasSfx(SfxAction action) const;
    // Number of pool voices (0..kVoicePoolSize) whose sf::Sound is currently in
    // the Playing status. Observation hook for the T17 test suite.
    int activeVoices() const;
    // Volume (0-100 %) of the voice currently in pool slot `slot`; a free or
    // out-of-range slot reads 0.0f. Observation hook for the T17 test suite.
    float voiceVolume(std::size_t slot) const;
    // Volume (0-100 %) of the currently streaming track, 0.0f when none.
    // Observation hook for the T17 test suite.
    float musicVolumeValue() const;
    // Whether the currently streaming track is set to loop, false when none.
    // Observation hook for the T17 test suite.
    bool musicLooping() const;

    // --- Ambient music (assets/audio/music/<track>.wav, seamless loop) ---
    bool playMusic(const std::string& track);
    void stopMusic();
    const std::string& currentTrack() const;
    bool isPlayingMusic() const;

    // --- Master volume & mute (0.0f..1.0f scale, applied immediately) ---
    void setSoundVolume(float volume);
    void setMusicVolume(float volume);
    void setSoundMuted(bool muted);
    void setMusicMuted(bool muted);
    float getSoundVolume() const;
    float getMusicVolume() const;
    bool isSoundMuted() const;
    bool isMusicMuted() const;

private:
    std::map<SfxAction, sf::SoundBuffer> mSfxBuffers;
    std::string mTheme;
    // Lazy-assigned voices: a null slot is a free voice (remaining time 0),
    // which the steal rule naturally prefers. sf::Sound has no default
    // constructor in SFML 3.0.2, hence the unique_ptr holder.
    std::array<std::unique_ptr<sf::Sound>, kVoicePoolSize> mVoices;
    std::string mTrack;
    std::unique_ptr<sf::Music> mMusic;  // streamed via openFromFile
    float mSoundVolume = 1.0f;
    float mMusicVolume = 1.0f;
    bool mSoundMuted = false;
    bool mMusicMuted = false;

    void applySoundVolume() const;
    void applyMusicVolume() const;
};

}  // namespace audio
