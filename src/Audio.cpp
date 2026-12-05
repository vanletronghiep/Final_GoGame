// AI-assisted: see QAI16
// BUG B1 FIX (mandatory, near the top): The pre-3.x design of AudioManager kept an
// empty update() tick hook that the caller was supposed to poll every frame so the
// class could manually re-seek the music stream when it reached the end — a per-frame
// re-seek hack that could stutter and drift. SFML 3.0.2 makes that hook unnecessary:
// SoundStream::setLooping(true) (inherited by Music) loops the track natively and
// seamlessly at the seam, because Music's internal loopSpan defaults to the whole
// file and onLoop() rewinds to the loop start automatically. This file therefore
// contains NO update() polling, timer, or per-frame re-seek logic by design — do not
// reintroduce it.

#include "Audio.h"

#include <algorithm>
#include <filesystem>
#include <iostream>

#include <Paths.h>

namespace audio {

namespace {

// Resolve the audio directory through the shared asset path helper.
std::filesystem::path audioDir() {
    return assetPath("audio");
}

std::filesystem::path themesDir() {
    return audioDir() / "themes";
}

std::filesystem::path musicDir() {
    return audioDir() / "music";
}

constexpr std::array<SfxAction, 4> kAllActions = {
    SfxAction::Place, SfxAction::Capture, SfxAction::Error, SfxAction::Pass};

std::string actionName(SfxAction action) {
    switch (action) {
        case SfxAction::Place:
            return "place";
        case SfxAction::Capture:
            return "capture";
        case SfxAction::Error:
            return "error";
        case SfxAction::Pass:
            return "pass";
    }
    return "";  // unreachable; keeps the switch exhaustive
}

float clampVolume(float volume) {
    return std::clamp(volume, 0.0f, 1.0f);
}

// Master scale (0..1) -> SFML's 0-100 % scale; mute wins and silences the source.
float percentScale(float volume, bool muted) {
    return muted ? 0.0f : volume * 100.0f;
}

}  // namespace

AudioManager::AudioManager() = default;

AudioManager::~AudioManager() = default;

bool AudioManager::loadTheme(const std::string& theme) {
    // Clear state first: a failing load must leave no half-loaded theme behind.
    mSfxBuffers.clear();
    mTheme.clear();

    const std::filesystem::path dir = themesDir() / theme;
    bool allLoaded = true;
    for (SfxAction action : kAllActions) {
        sf::SoundBuffer buffer;
        const std::filesystem::path file = (dir / (actionName(action) + ".wav"));
        if (!buffer.loadFromFile(file)) {
            allLoaded = false;  // keep going so one diagnostic line names every missing file
        } else {
            mSfxBuffers.emplace(action, std::move(buffer));
        }
    }

    if (!allLoaded) {
        mSfxBuffers.clear();
        std::cout << "[audio] loadTheme(\"" << theme << "\") failed: one or more "
                     "<action>.wav files under "
                  << dir << " are missing or unreadable" << std::endl;
        return false;
    }

    mTheme = theme;
    applySoundVolume();  // respect any volume set before the first theme loaded
    return true;
}

const std::string& AudioManager::currentTheme() const {
    return mTheme;
}

bool AudioManager::hasSfx(SfxAction action) const {
    return mSfxBuffers.find(action) != mSfxBuffers.end();
}

int AudioManager::activeVoices() const {
    int count = 0;
    for (std::size_t i = 0; i < kVoicePoolSize; ++i) {
        if (mVoices[i] && mVoices[i]->getStatus() == sf::SoundSource::Status::Playing) {
            ++count;
        }
    }
    return count;
}

float AudioManager::voiceVolume(std::size_t slot) const {
    if (slot >= kVoicePoolSize || !mVoices[slot]) {
        return 0.0f;
    }
    return mVoices[slot]->getVolume();
}

float AudioManager::musicVolumeValue() const {
    return mMusic ? mMusic->getVolume() : 0.0f;
}

bool AudioManager::musicLooping() const {
    return mMusic && mMusic->isLooping();
}

bool AudioManager::playSfx(SfxAction action) {
    const auto it = mSfxBuffers.find(action);
    if (it == mSfxBuffers.end()) {
        return false;  // no buffer for this action: silent no-op, never throw
    }
    const sf::SoundBuffer& buffer = it->second;

    // Voice-steal rule: take the voice with the smallest remaining time.
    // Free slots (null) and already-finished voices count as remaining 0,
    // so they are preferred; ties break toward the lowest index.
    const sf::Time zero;  // default-constructed Time is epoch (== zero)
    std::size_t chosen = 0;
    sf::Time bestRemaining = zero;
    bool haveBest = false;  // sentinel-less min: first slot wins, ties keep lowest index
    for (std::size_t i = 0; i < kVoicePoolSize; ++i) {
        sf::Time remaining = zero;
        const sf::SoundSource::Status status =
            mVoices[i] ? mVoices[i]->getStatus() : sf::SoundSource::Status::Stopped;
        if (status == sf::SoundSource::Status::Playing) {
            const sf::Time played = mVoices[i]->getPlayingOffset();
            const sf::Time total = mVoices[i]->getBuffer().getDuration();
            remaining = total > played ? total - played : zero;
        }
        // null slot, stopped (finished) or paused keeps remaining == zero
        if (!haveBest || remaining < bestRemaining) {
            haveBest = true;
            bestRemaining = remaining;
            chosen = i;
        }
    }

    if (!mVoices[chosen]) {
        mVoices[chosen] = std::make_unique<sf::Sound>(buffer);
    } else {
        mVoices[chosen]->setBuffer(buffer);  // stops any old playback, then restart below
    }
    mVoices[chosen]->setVolume(percentScale(mSoundVolume, mSoundMuted));
    mVoices[chosen]->play();
    return true;
}

bool AudioManager::playMusic(const std::string& track) {
    const std::filesystem::path file = musicDir() / (track + ".wav");

    // Open into a spare object first: on failure the previously playing
    // track stays untouched ("previous state intact").
    auto next = std::make_unique<sf::Music>();
    try {
        if (!next->openFromFile(file)) {
            std::cout << "[audio] playMusic(\"" << track << "\") failed: " << file
                      << " could not be opened" << std::endl;
            return false;
        }
    } catch (const std::exception& e) {
        std::cout << "[audio] playMusic(\"" << track << "\") failed: " << file << " — "
                  << e.what() << std::endl;
        return false;
    }

    // Bug B1 fix: the native whole-file loop replaces the removed update()
    // re-seek hook (see the mandatory comment at the top of this file).
    next->setLooping(true);
    next->setVolume(percentScale(mMusicVolume, mMusicMuted));
    next->play();

    if (mMusic) {
        mMusic->stop();
    }
    mMusic = std::move(next);
    mTrack = track;
    return true;
}

void AudioManager::stopMusic() {
    if (mMusic) {
        mMusic->stop();
    }
    mTrack.clear();
}

const std::string& AudioManager::currentTrack() const {
    return mTrack;
}

bool AudioManager::isPlayingMusic() const {
    return mMusic && mMusic->getStatus() == sf::SoundSource::Status::Playing;
}

void AudioManager::applySoundVolume() const {
    // Applied to every pool voice so already-played SFX change level instantly,
    // not just future plays.
    const float percent = percentScale(mSoundVolume, mSoundMuted);
    for (std::size_t i = 0; i < kVoicePoolSize; ++i) {
        if (mVoices[i]) {
            mVoices[i]->setVolume(percent);
        }
    }
}

void AudioManager::applyMusicVolume() const {
    // Mute ≠ stop: the stream keeps playing (silent) — never stop/pause it.
    if (mMusic) {
        mMusic->setVolume(percentScale(mMusicVolume, mMusicMuted));
    }
}

void AudioManager::setSoundVolume(float volume) {
    mSoundVolume = clampVolume(volume);
    applySoundVolume();
}

void AudioManager::setMusicVolume(float volume) {
    mMusicVolume = clampVolume(volume);
    applyMusicVolume();
}

void AudioManager::setSoundMuted(bool muted) {
    mSoundMuted = muted;
    applySoundVolume();
}

void AudioManager::setMusicMuted(bool muted) {
    mMusicMuted = muted;
    applyMusicVolume();
}

float AudioManager::getSoundVolume() const {
    return mSoundVolume;
}

float AudioManager::getMusicVolume() const {
    return mMusicVolume;
}

bool AudioManager::isSoundMuted() const {
    return mSoundMuted;
}

bool AudioManager::isMusicMuted() const {
    return mMusicMuted;
}

}  // namespace audio
