#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace primordia::audio {

struct AudioTelemetry {
    float lavaIntensity = 0.0f;       // [0..1] from lava volume & eruption rate
    float steamIntensity = 0.0f;      // [0..1] from live lava+water reactEvents!
    float tsunamiIntensity = 0.0f;    // [0..1] from active tsunami / max water speed
    float rainIntensity = 0.0f;       // [0..1] from rainRate
    float breathMode = 0.0f;          // 0 = idle, 1 = inhale, 2 = exhale
    float breathMaterial = 0.0f;      // 1 = sand, 2 = water, 3 = lava, 4 = soil
    float breathFill = 0.0f;          // [0..1] pitch rises as orb fills!
    float shamanDrumIntensity = 0.0f; // [0..1] rhythmic tribal drums during Totem ritual
    float surfIntensity = 1.0f;       // [0..1] ocean surf wash (1.0 in Primordia, 0.0 in Hub/Helioclast)
    float combatIntensity = 0.0f;     // [0..1] drives music percussion & harmonic energy
    int musicMode = 0;                // 0 = Hub, 1 = Primordia, 2 = Helioclast
    float musicVolume = 0.55f;
    float masterVolume = 0.45f;
};

// Zero-asset procedural real-time miniaudio DSP soundscape & polyphonic music engine:
//   - Layered coastal ocean surf wash, volcanic magma rumble, steam burst, tsunami roar (Primordia)
//   - Distinct procedural stereo soundtracks for AETHERIA Hub, PRIMORDIA, and HELIOCLAST
//   - Crystalline laser snap, enemy shatter, and elemental reaction synth pulses
// Cleanly disabled in --headless mode so CI/automated harnesses never touch audio hardware.
class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine() { Shutdown(); }
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool Initialize(bool headless);
    void Shutdown();

    void UpdateTelemetry(const AudioTelemetry& telemetry) noexcept;
    void TriggerChime(bool victoryChord = false) noexcept;
    void TriggerImpactBoom() noexcept;
    void TriggerLaserSnap() noexcept;
    void TriggerEnemyShatter() noexcept;
    void TriggerReactionPulse(int kind) noexcept;
    void TriggerThunder() noexcept;
    void TriggerCommBeep(bool urgent = false) noexcept;

    // Real 48 kHz WAV voiceover narration playback (auto-ducks music & SFX cleanly, skipped in --headless)
    bool PlayVoiceWav(const std::string& filename);
    bool QueueVoiceWav(const std::string& filename);
    void StopVoice() noexcept;
    bool IsVoicePlaying() const noexcept;
    float VoiceLevel() const noexcept;       // Live smoothed [0..1] amplitude envelope for waveform bars
    float VoiceProgress() const noexcept;    // [0..1] playback progress of active voice line
    float VoiceDurationSec() const noexcept; // Total duration (s) of active/last loaded voice line

    bool IsRunning() const noexcept { return running_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool running_ = false;
};

} // namespace primordia::audio
