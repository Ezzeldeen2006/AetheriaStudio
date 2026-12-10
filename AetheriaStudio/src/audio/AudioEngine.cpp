#include "audio/AudioEngine.hpp"

#include "core/Log.hpp"

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_WAV
#define MA_NO_FLAC
#define MA_NO_MP3
#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace primordia::audio {

namespace {

constexpr float kTwoPi = 6.28318530718f;

inline float MidiToFreq(int midi) noexcept {
    return 440.0f * std::pow(2.0f, (static_cast<float>(midi) - 69.0f) / 12.0f);
}

inline float WrapPhase(float p) noexcept {
    p -= std::floor(p);
    return p;
}

std::filesystem::path GetExecutableDir() {
#ifdef _WIN32
    char buf[MAX_PATH]{};
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buf).parent_path();
    }
#endif
    return {};
}

std::filesystem::path ResolveVoiceWavPath(const std::string& filename) {
    std::error_code ec;
    std::vector<std::filesystem::path> candidates = {
        std::filesystem::path("data/audio/vo") / filename,
        std::filesystem::path("../data/audio/vo") / filename,
        std::filesystem::path("../../data/audio/vo") / filename,
        std::filesystem::path(filename)
    };
    const auto exeDir = GetExecutableDir();
    if (!exeDir.empty()) {
        candidates.push_back(exeDir / "data/audio/vo" / filename);
        candidates.push_back(exeDir / "../data/audio/vo" / filename);
        candidates.push_back(exeDir / "../../data/audio/vo" / filename);
    }
    for (const auto& c : candidates) {
        if (std::filesystem::exists(c, ec) && std::filesystem::is_regular_file(c, ec)) {
            return c;
        }
    }
    return {};
}

bool DecodeVoiceWavMono(const std::filesystem::path& resolved, uint32_t devRate, std::vector<float>& outSamples) {
    std::ifstream ifs(resolved, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (bytes.size() < 44 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return false;
    }

    uint16_t audioFmt = 0, channels = 1, bitsPerSample = 16;
    uint32_t sampleRate = 48000;
    const uint8_t* dataPtr = nullptr;
    uint32_t dataSize = 0;

    size_t off = 12;
    while (off + 8 <= bytes.size()) {
        uint32_t chunkSize = 0;
        std::memcpy(&chunkSize, bytes.data() + off + 4, 4);
        if (off + 8 + chunkSize > bytes.size()) break;
        if (std::memcmp(bytes.data() + off, "fmt ", 4) == 0 && chunkSize >= 16) {
            std::memcpy(&audioFmt, bytes.data() + off + 8, 2);
            std::memcpy(&channels, bytes.data() + off + 10, 2);
            std::memcpy(&sampleRate, bytes.data() + off + 12, 4);
            std::memcpy(&bitsPerSample, bytes.data() + off + 22, 2);
        } else if (std::memcmp(bytes.data() + off, "data", 4) == 0) {
            dataPtr = bytes.data() + off + 8;
            dataSize = chunkSize;
        }
        off += 8 + chunkSize + (chunkSize & 1u);
    }
    if (audioFmt != 1 || bitsPerSample != 16 || channels == 0 || !dataPtr || dataSize < 2) {
        return false;
    }

    const size_t totalFrames = dataSize / (2u * channels);
    if (totalFrames == 0) return false;
    std::vector<float> mono(totalFrames);
    for (size_t f = 0; f < totalFrames; ++f) {
        float sum = 0.0f;
        for (uint16_t ch = 0; ch < channels; ++ch) {
            int16_t s = 0;
            std::memcpy(&s, dataPtr + (f * channels + ch) * 2u, 2);
            sum += static_cast<float>(s) * (1.0f / 32768.0f);
        }
        mono[f] = sum / static_cast<float>(channels);
    }

    // Resample if WAV sample rate differs from actual playback device sample rate
    if (sampleRate != devRate && sampleRate > 1000u && totalFrames > 1) {
        const double ratio = static_cast<double>(sampleRate) / static_cast<double>(devRate);
        const size_t outCount = std::max<size_t>(1u, static_cast<size_t>(static_cast<double>(totalFrames) / ratio));
        outSamples.resize(outCount);
        for (size_t i = 0; i < outCount; ++i) {
            double srcPos = static_cast<double>(i) * ratio;
            size_t i0 = std::min(static_cast<size_t>(srcPos), totalFrames - 1);
            size_t i1 = std::min(i0 + 1, totalFrames - 1);
            float frac = static_cast<float>(srcPos - static_cast<double>(i0));
            outSamples[i] = mono[i0] * (1.0f - frac) + mono[i1] * frac;
        }
    } else {
        outSamples = std::move(mono);
    }

    // 5 ms smooth fade-in / fade-out anti-click guard
    const size_t fadeN = std::min<size_t>(outSamples.size() / 4u, static_cast<size_t>(devRate / 200u));
    for (size_t i = 0; i < fadeN; ++i) {
        float g = static_cast<float>(i) / static_cast<float>(std::max<size_t>(fadeN, 1u));
        outSamples[i] *= g;
        outSamples[outSamples.size() - 1u - i] *= g;
    }
    return !outSamples.empty();
}

} // namespace

struct AudioEngine::Impl {
    ma_device device{};
    std::atomic<float> lava{0.0f};
    std::atomic<float> steam{0.0f};
    std::atomic<float> tsunami{0.0f};
    std::atomic<float> rain{0.0f};
    std::atomic<float> breath{0.0f};
    std::atomic<float> breathMat{0.0f};
    std::atomic<float> breathFill{0.0f};
    std::atomic<float> shamanDrum{0.0f};
    std::atomic<float> surf{1.0f};
    std::atomic<float> combat{0.0f};
    std::atomic<int> musicMode{0};
    std::atomic<float> musicVolume{0.55f};
    std::atomic<float> volume{0.45f};

    std::atomic<int> chimeTrigger{0};     // 1 = totem chime, 2 = victory arpeggio
    std::atomic<int> boomTrigger{0};      // 1 = meteor / eruption shockwave boom
    std::atomic<int> snapTrigger{0};      // 1 = crystalline laser/construct snap
    std::atomic<int> shatterTrigger{0};   // 1 = glassy enemy shatter
    std::atomic<int> reactionTrigger{-1}; // 0 = ThermalShock, 1 = HarmonicMelt, 2 = CryoShatter
    std::atomic<int> thunderTrigger{0};   // 1 = rolling storm thunderclap
    std::atomic<int> commTrigger{0};      // 1 = allied comm chirp, 2 = hostile A.E.G.I.S. alert

    // Audio-thread DSP state (never touched outside audio callback)
    uint32_t rng = 0x1337BEEFu;
    float lpSurf = 0.0f;
    float lpLava = 0.0f;
    float hpSteamPrev = 0.0f;
    float hpHatPrev = 0.0f;
    float lpBreath = 0.0f;
    float phaseSurfLfo = 0.0f;
    float phaseRumble = 0.0f;
    float phaseBreath = 0.0f;
    float drumPhase = 0.0f;

    float chimeEnv = 0.0f;
    float chimePhase1 = 0.0f;
    float chimePhase2 = 0.0f;
    float chimePhase3 = 0.0f;
    bool chimeVictory = false;

    float boomEnv = 0.0f;
    float boomPhase = 0.0f;

    float snapEnv = 0.0f;
    float snapPhase1 = 0.0f;
    float snapPhase2 = 0.0f;

    float shatterEnv = 0.0f;
    float shatterPhase1 = 0.0f;
    float shatterPhase2 = 0.0f;

    float reactEnv = 0.0f;
    float reactPhase = 0.0f;
    int reactKind = 0;

    float thunderEnv = 0.0f;
    float thunderCrackEnv = 0.0f;
    float lpThunder = 0.0f;

    float commEnv = 0.0f;
    float commTime = 0.0f;
    float commPhase = 0.0f;
    bool commUrgent = false;

    // Polyphonic Procedural Music Sequencer State
    double stepAccum = 0.0;
    int lastStepIdx = -1;
    std::array<float, 3> modeGain{1.0f, 0.0f, 0.0f};
    float smoothMasterVol = 0.45f;
    float smoothMusicVol = 0.55f;
    float smoothSurfAmt = 0.0f;
    float smoothLavaAmt = 0.0f;
    float padPhasesL[4]{};
    float padPhasesR[4]{};
    float bassPhase = 0.0f;
    float bassEnv = 0.0f;
    float bassFreq = 110.0f;
    float leadPhase = 0.0f;
    float leadHarmPhase = 0.0f;
    float leadEnv = 0.0f;
    float leadFreq = 440.0f;
    float percEnv = 0.0f;
    float percPhase = 0.0f;
    float hatEnv = 0.0f;
    float lpMusicL = 0.0f;
    float lpMusicR = 0.0f;

    // Spoken Voiceover PCM Channel (48 kHz mono float, swapped safely under voiceMutex)
    std::mutex voiceMutex;
    std::vector<float> voiceSamples;
    std::deque<std::vector<float>> voiceQueue;
    size_t voiceCursor = 0;
    size_t voiceGapSamples = 0;
    std::atomic<bool> voicePlaying{false};
    std::atomic<float> voiceLevel{0.0f};
    std::atomic<float> voiceProgress{1.0f};
    std::atomic<float> voiceDurationSec{0.0f};
    float smoothVoiceDuck = 1.0f;
    float smoothVoiceEnv = 0.0f;

    float NextNoise() noexcept {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<int32_t>(rng)) * (1.0f / 2147483648.0f);
    }

    static void DataCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount);
};

void AudioEngine::Impl::DataCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
    auto* st = static_cast<AudioEngine::Impl*>(pDevice->pUserData);
    auto* out = static_cast<float*>(pOutput);
    if (!st || !out) return;

    const float sr = static_cast<float>(pDevice->sampleRate);
    const float invSr = 1.0f / std::max(sr, 1.0f);

    const float lavaAmt    = st->lava.load(std::memory_order_relaxed);
    const float steamAmt   = st->steam.load(std::memory_order_relaxed);
    const float tsunamiAmt = st->tsunami.load(std::memory_order_relaxed);
    const float rainAmt    = st->rain.load(std::memory_order_relaxed);
    const float breathMode = st->breath.load(std::memory_order_relaxed);
    const float breathMat  = st->breathMat.load(std::memory_order_relaxed);
    const float breathFill = st->breathFill.load(std::memory_order_relaxed);
    const float drumAmt    = st->shamanDrum.load(std::memory_order_relaxed);
    const float surfAmt    = st->surf.load(std::memory_order_relaxed);
    const float combatAmt  = st->combat.load(std::memory_order_relaxed);
    const int   curMode    = std::clamp(st->musicMode.load(std::memory_order_relaxed), 0, 2);
    const float musicVol   = st->musicVolume.load(std::memory_order_relaxed);
    const float masterVol  = st->volume.load(std::memory_order_relaxed);

    int trig = st->chimeTrigger.exchange(0, std::memory_order_relaxed);
    if (trig != 0) {
        st->chimeEnv = 1.0f;
        st->chimeVictory = (trig == 2);
    }
    if (st->boomTrigger.exchange(0, std::memory_order_relaxed) != 0) {
        st->boomEnv = 1.0f;
        st->boomPhase = 0.0f;
    }
    if (st->snapTrigger.exchange(0, std::memory_order_relaxed) != 0) {
        st->snapEnv = 1.0f;
        st->snapPhase1 = 0.0f;
        st->snapPhase2 = 0.0f;
    }
    if (st->shatterTrigger.exchange(0, std::memory_order_relaxed) != 0) {
        st->shatterEnv = 1.0f;
        st->shatterPhase1 = 0.0f;
        st->shatterPhase2 = 0.0f;
    }
    int rTrig = st->reactionTrigger.exchange(-1, std::memory_order_relaxed);
    if (rTrig >= 0) {
        st->reactKind = rTrig;
        st->reactEnv = 1.0f;
        st->reactPhase = 0.0f;
    }
    if (st->thunderTrigger.exchange(0, std::memory_order_relaxed) != 0) {
        st->thunderEnv = 1.0f;
        st->thunderCrackEnv = 1.0f;
    }
    int cTrig = st->commTrigger.exchange(0, std::memory_order_relaxed);
    if (cTrig != 0) {
        st->commEnv = 1.0f;
        st->commTime = 0.0f;
        st->commPhase = 0.0f;
        st->commUrgent = (cTrig == 2);
    }

    // Chord progressions & scales for the 3 experiences:
    // Mode 0 (Hub): Lush Cmaj9 -> Am9 -> Fmaj9 -> G6
    static constexpr int kHubChords[4][4] = {
        {48, 55, 62, 64}, // C3, G3, D4, E4
        {45, 52, 59, 60}, // A2, E3, B3, C4
        {41, 48, 55, 57}, // F2, C3, G3, A3
        {43, 50, 57, 59}  // G2, D3, A3, B3
    };
    static constexpr int kHubArp[16] = {60, 64, 67, 71, 74, 71, 67, 64, 57, 60, 64, 67, 71, 67, 64, 60};

    // Mode 1 (PRIMORDIA): D Dorian Pentatonic (Dm9 -> Bbmaj7 -> Gm7 -> A7sus4)
    static constexpr int kPrimChords[4][4] = {
        {38, 50, 57, 64}, // D2, D3, A3, E4
        {46, 53, 57, 62}, // Bb2, F3, A3, D4
        {43, 50, 53, 58}, // G2, D3, F3, Bb3
        {45, 52, 57, 62}  // A2, E3, A3, D4
    };
    static constexpr int kPrimMelody[16] = {62, 64, 65, 69, 72, 69, 65, 64, 62, 69, 67, 65, 64, 62, 57, 62};

    // Mode 2 (HELIOCLAST): Celestial A Aeolian / C Lydian (Am9 -> Fmaj7#11 -> Cmaj9 -> Em7)
    static constexpr int kHelioChords[4][4] = {
        {45, 52, 59, 64}, // A2, E3, B3, E4
        {41, 48, 55, 60}, // F2, C3, G3, C4
        {48, 55, 62, 67}, // C3, G3, D4, G4
        {40, 47, 55, 62}  // E2, B2, G3, D4
    };
    static constexpr int kHelioArp[16] = {57, 64, 67, 71, 76, 71, 67, 64, 60, 67, 71, 74, 79, 74, 71, 67};

    const float stepDurSec = (curMode == 2) ? 0.145f : ((curMode == 1) ? 0.21f : 0.30f);
    const float smoothCoeff = 1.0f - std::exp(-invSr * 45.0f);

    // Acquire voice lock ONCE per audio buffer (not 48,000x/sec per sample!) to prevent lock contention clicks
    std::unique_lock<std::mutex> voiceLock(st->voiceMutex, std::try_to_lock);
    const bool voiceLocked = voiceLock.owns_lock();

    for (ma_uint32 i = 0; i < frameCount; ++i) {
        float n = st->NextNoise();

        // De-click volume & continuous ambient telemetry per sample
        st->smoothMasterVol += (masterVol - st->smoothMasterVol) * smoothCoeff;
        st->smoothMusicVol  += (musicVol - st->smoothMusicVol) * smoothCoeff;
        st->smoothSurfAmt   += (surfAmt - st->smoothSurfAmt) * smoothCoeff;
        st->smoothLavaAmt   += (lavaAmt - st->smoothLavaAmt) * smoothCoeff;

        // Smooth crossfade envelope on music mode transitions (eliminates abrupt chord pops)
        for (int m = 0; m < 3; ++m) {
            float target = (m == curMode) ? 1.0f : 0.0f;
            st->modeGain[m] += (target - st->modeGain[m]) * invSr * 3.0f;
        }
        const float activeModeGain = std::clamp(st->modeGain[curMode], 0.0f, 1.0f);

        // Advance procedural music sequencer via smooth phase accumulator (zero tempo-switch index jump!)
        st->stepAccum += static_cast<double>(invSr) / static_cast<double>(stepDurSec);
        int stepIdx = static_cast<int>(st->stepAccum);
        int barStep = stepIdx & 15;
        int chordIdx = (stepIdx >> 4) & 3;

        if (stepIdx != st->lastStepIdx) {
            st->lastStepIdx = stepIdx;
            if (curMode == 0) {
                if ((barStep & 1) == 0) {
                    st->leadFreq = MidiToFreq(kHubArp[barStep]);
                    st->leadEnv = 0.55f;
                }
                if (barStep == 0 || barStep == 8) {
                    st->bassFreq = MidiToFreq(kHubChords[chordIdx][0] - 12);
                    st->bassEnv = 0.65f;
                }
            } else if (curMode == 1) {
                if (barStep % 2 == 0 || (combatAmt > 0.35f && barStep % 3 == 0)) {
                    st->leadFreq = MidiToFreq(kPrimMelody[barStep]);
                    st->leadEnv = 0.72f;
                }
                if (barStep == 0 || barStep == 6 || barStep == 12) {
                    st->bassFreq = MidiToFreq(kPrimChords[chordIdx][0]);
                    st->bassEnv = 0.78f;
                }
                if (combatAmt > 0.18f && (barStep == 0 || barStep == 4 || barStep == 8 || barStep == 12)) {
                    st->percEnv = 0.55f + 0.45f * combatAmt;
                    st->percPhase = 0.0f;
                }
            } else {
                // HELIOCLAST: Crisp 16th-note crystalline arpeggio + driving cosmic pulse
                st->leadFreq = MidiToFreq(kHelioArp[barStep]);
                st->leadEnv = (barStep % 4 == 0) ? 0.92f : 0.58f;
                if (barStep % 4 == 0 || (combatAmt > 0.35f && barStep % 2 == 0)) {
                    st->bassFreq = MidiToFreq(kHelioChords[chordIdx][0] - 12);
                    st->bassEnv = (barStep % 4 == 0) ? 0.85f : 0.55f;
                }
                if (combatAmt > 0.10f) {
                    if (barStep % 4 == 0) {
                        st->percEnv = 0.50f + 0.50f * combatAmt;
                        st->percPhase = 0.0f;
                    }
                    if (barStep % 2 == 1) {
                        st->hatEnv = 0.35f + 0.55f * combatAmt;
                    }
                }
            }
        }

        // Synthesize warm stereo chord pad (blended by modeGain)
        const int* activeChord = (curMode == 2) ? kHelioChords[chordIdx]
                               : ((curMode == 1) ? kPrimChords[chordIdx] : kHubChords[chordIdx]);
        float padL = 0.0f;
        float padR = 0.0f;
        for (int v = 0; v < 4; ++v) {
            float f = MidiToFreq(activeChord[v]);
            st->padPhasesL[v] = WrapPhase(st->padPhasesL[v] + invSr * (f * 0.997f));
            st->padPhasesR[v] = WrapPhase(st->padPhasesR[v] + invSr * (f * 1.003f));
            float wL = std::sin(st->padPhasesL[v] * kTwoPi) + 0.22f * std::sin(st->padPhasesL[v] * kTwoPi * 2.0f);
            float wR = std::sin(st->padPhasesR[v] * kTwoPi) + 0.22f * std::sin(st->padPhasesR[v] * kTwoPi * 2.0f);
            padL += wL * 0.16f;
            padR += wR * 0.16f;
        }

        // Synthesize ADSR plucked lead (kalimba/marimba in Primordia, crystal synth in Helioclast, celesta in Hub)
        float leadSig = 0.0f;
        if (st->leadEnv > 0.002f) {
            st->leadPhase = WrapPhase(st->leadPhase + invSr * st->leadFreq);
            st->leadHarmPhase = WrapPhase(st->leadHarmPhase + invSr * st->leadFreq * (curMode == 2 ? 2.0f : 3.0f));
            float body = std::sin(st->leadPhase * kTwoPi);
            float overtone = std::sin(st->leadHarmPhase * kTwoPi) * (curMode == 2 ? 0.35f : 0.18f) * st->leadEnv;
            leadSig = (body + overtone) * st->leadEnv * 0.22f;
            st->leadEnv *= std::exp(-invSr * (curMode == 0 ? 3.8f : (curMode == 1 ? 6.5f : 8.5f)));
        }

        // Synthesize warm sub-bass pulse
        float bassSig = 0.0f;
        if (st->bassEnv > 0.002f) {
            st->bassPhase = WrapPhase(st->bassPhase + invSr * st->bassFreq);
            float sub = std::sin(st->bassPhase * kTwoPi);
            float warm = std::tanh((sub + 0.35f * std::sin(st->bassPhase * kTwoPi * 2.0f)) * 1.3f);
            bassSig = warm * st->bassEnv * 0.22f;
            st->bassEnv *= std::exp(-invSr * (curMode == 2 ? 5.2f : 3.2f));
        }

        // Synthesize light rhythmic kick & hi-hat shimmer during combat
        float musicPerc = 0.0f;
        if (st->percEnv > 0.002f) {
            float pFreq = 46.0f + 78.0f * st->percEnv;
            st->percPhase = WrapPhase(st->percPhase + invSr * pFreq);
            musicPerc += std::sin(st->percPhase * kTwoPi) * st->percEnv * 0.22f;
            st->percEnv *= std::exp(-invSr * 16.0f);
        }
        if (st->hatEnv > 0.002f) {
            float hpN = n - st->hpHatPrev;
            st->hpHatPrev = n * 0.82f + st->hpHatPrev * 0.18f;
            musicPerc += hpN * st->hatEnv * 0.06f;
            st->hatEnv *= std::exp(-invSr * 34.0f);
        }

        float rawMusL = padL * 0.55f + leadSig * 0.90f + bassSig + musicPerc;
        float rawMusR = padR * 0.55f + leadSig * 0.72f + bassSig + musicPerc;
        st->lpMusicL += 0.24f * (rawMusL - st->lpMusicL);
        st->lpMusicR += 0.24f * (rawMusR - st->lpMusicR);
        float musGain = st->smoothMusicVol * activeModeGain * (curMode == 0 ? 0.52f : 0.68f);
        float musL = st->lpMusicL * musGain;
        float musR = st->lpMusicR * musGain;

        // 1. Calm ocean surf (smoothed & gated so Hub/HELIOCLAST never click or hear waves)
        float surfSig = 0.0f;
        if (st->smoothSurfAmt > 0.002f || tsunamiAmt > 0.005f) {
            st->phaseSurfLfo = WrapPhase(st->phaseSurfLfo + invSr * 0.14f);
            float surfLfo = 0.55f + 0.45f * std::sin(st->phaseSurfLfo * kTwoPi);
            st->lpSurf += 0.045f * (n - st->lpSurf);
            surfSig = st->lpSurf * (0.11f * surfLfo * st->smoothSurfAmt + 0.40f * tsunamiAmt);
        }

        // 2. Deep volcanic magma rumble (Primordia only)
        float rumble = 0.0f;
        if (st->smoothLavaAmt > 0.002f) {
            st->phaseRumble = WrapPhase(st->phaseRumble + invSr * 52.0f);
            st->lpLava += 0.012f * (n - st->lpLava);
            rumble = (std::sin(st->phaseRumble * kTwoPi) * 0.35f + st->lpLava * 2.4f) * st->smoothLavaAmt * 0.28f;
        }

        // 3. High-frequency sizzling lava+water steam hiss + rain patter
        float hp = n - st->hpSteamPrev;
        st->hpSteamPrev = n * 0.85f + st->hpSteamPrev * 0.15f;
        float sizzle = hp * (steamAmt * 0.26f + rainAmt * 0.12f);

        // 4. Elemental Breath harmonic air swirl (Primordia)
        float breathSig = 0.0f;
        if (breathMode > 0.5f) {
            float baseFreq = (breathMat > 2.5f && breathMat < 3.5f) ? 145.0f
                           : ((breathMat > 1.5f && breathMat < 2.5f) ? 350.0f : 265.0f);
            float freq = baseFreq * (0.85f + 0.45f * breathFill) * ((breathMode < 1.5f) ? 1.12f : 0.88f);
            st->phaseBreath = WrapPhase(st->phaseBreath + invSr * freq);
            st->lpBreath += 0.08f * (n - st->lpBreath);
            breathSig = (st->lpBreath * 0.65f + std::sin(st->phaseBreath * kTwoPi) * 0.22f) * 0.24f;
        }

        // 4b. Rhythmic Tribal Shaman Drum Pulse during Totem awakening rituals
        float drumSig = 0.0f;
        if (drumAmt > 0.02f) {
            st->drumPhase = WrapPhase(st->drumPhase + invSr * 2.4f);
            float beatEnv = std::exp(-st->drumPhase * 9.0f);
            drumSig = std::sin(st->drumPhase * kTwoPi * 38.0f) * beatEnv * drumAmt * 0.24f;
        }

        // 5. Shimmering pentatonic chime
        float chimeSig = 0.0f;
        if (st->chimeEnv > 0.001f) {
            float f1 = st->chimeVictory ? 523.25f : 440.0f;
            float f2 = st->chimeVictory ? 659.25f : 554.37f;
            float f3 = st->chimeVictory ? 783.99f : 659.25f;
            st->chimePhase1 = WrapPhase(st->chimePhase1 + invSr * f1);
            st->chimePhase2 = WrapPhase(st->chimePhase2 + invSr * f2);
            st->chimePhase3 = WrapPhase(st->chimePhase3 + invSr * f3);
            chimeSig = (std::sin(st->chimePhase1 * kTwoPi) * 0.5f
                      + std::sin(st->chimePhase2 * kTwoPi) * 0.35f
                      + std::sin(st->chimePhase3 * kTwoPi) * 0.25f) * st->chimeEnv * 0.24f;
            st->chimeEnv *= std::exp(-invSr * (st->chimeVictory ? 1.2f : 2.6f));
        }

        // 6. Sub-bass Meteor / Eruption / Boss Shockwave Boom
        float boomSig = 0.0f;
        if (st->boomEnv > 0.002f) {
            float boomFreq = 26.0f + 56.0f * st->boomEnv;
            st->boomPhase = WrapPhase(st->boomPhase + invSr * boomFreq);
            boomSig = (std::sin(st->boomPhase * kTwoPi) * 0.85f + n * 0.35f) * st->boomEnv * 0.45f;
            st->boomEnv *= std::exp(-invSr * 3.0f);
        }

        // 7. Crystalline Laser Snap (construct place / upgrade / move snap)
        float snapSig = 0.0f;
        if (st->snapEnv > 0.002f) {
            st->snapPhase1 = WrapPhase(st->snapPhase1 + invSr * (740.0f + 320.0f * st->snapEnv));
            st->snapPhase2 = WrapPhase(st->snapPhase2 + invSr * 1480.0f);
            snapSig = (std::sin(st->snapPhase1 * kTwoPi) * 0.65f + std::sin(st->snapPhase2 * kTwoPi) * 0.30f) * st->snapEnv * 0.18f;
            st->snapEnv *= std::exp(-invSr * 18.0f);
        }

        // 8. Glassy Enemy Shatter
        float shatterSig = 0.0f;
        if (st->shatterEnv > 0.002f) {
            st->shatterPhase1 = WrapPhase(st->shatterPhase1 + invSr * 987.77f);
            st->shatterPhase2 = WrapPhase(st->shatterPhase2 + invSr * 1318.5f);
            shatterSig = (std::sin(st->shatterPhase1 * kTwoPi) * 0.55f
                        + std::sin(st->shatterPhase2 * kTwoPi) * 0.45f
                        + hp * 0.25f) * st->shatterEnv * 0.16f;
            st->shatterEnv *= std::exp(-invSr * 12.0f);
        }

        // 9. Distinct Alchemy Reaction Pulse (Thermal-Shock / Harmonic Melt / Cryo Shatter)
        float reactSig = 0.0f;
        if (st->reactEnv > 0.002f) {
            float rf = (st->reactKind == 0) ? (120.0f + 280.0f * st->reactEnv)
                     : ((st->reactKind == 1) ? (220.0f + 160.0f * st->reactEnv) : (680.0f + 440.0f * st->reactEnv));
            st->reactPhase = WrapPhase(st->reactPhase + invSr * rf);
            reactSig = (std::sin(st->reactPhase * kTwoPi) * 0.7f + std::sin(st->reactPhase * kTwoPi * 1.5f) * 0.3f) * st->reactEnv * 0.24f;
            st->reactEnv *= std::exp(-invSr * 9.5f);
        }

        // 10. Storm Thunderclap (sharp high-voltage crack + deep rolling sub-bass tail)
        float thunderSig = 0.0f;
        if (st->thunderEnv > 0.002f) {
            st->lpThunder += 0.018f * (n - st->lpThunder);
            float crack = n * st->thunderCrackEnv * 0.34f;
            float rumbleTail = std::tanh(st->lpThunder * 4.2f) * st->thunderEnv * 0.46f;
            thunderSig = crack + rumbleTail;
            st->thunderCrackEnv *= std::exp(-invSr * 14.0f);
            st->thunderEnv *= std::exp(-invSr * 0.85f);
        }

        // 11. Holo-Comm Radio Chirp (allied crisp two-tone vs hostile A.E.G.I.S. crimson warning)
        float commSig = 0.0f;
        if (st->commEnv > 0.002f) {
            st->commTime += invSr;
            float cf = st->commUrgent
                     ? ((st->commTime < 0.09f) ? 310.0f : 235.0f)
                     : ((st->commTime < 0.07f) ? 880.0f : 1320.0f);
            st->commPhase = WrapPhase(st->commPhase + invSr * cf);
            float tone = st->commUrgent
                       ? (std::sin(st->commPhase * kTwoPi) + 0.45f * std::sin(st->commPhase * kTwoPi * 3.0f))
                       : std::sin(st->commPhase * kTwoPi);
            commSig = tone * st->commEnv * 0.16f;
            st->commEnv *= std::exp(-invSr * (st->commUrgent ? 5.5f : 8.5f));
        }

        // 12. Real Spoken Cutscene Voiceover Channel (auto-ducks music, ambient & heavy booms; queues cleanly!)
        float voiceSig = 0.0f;
        bool hasVoice = false;
        if (voiceLocked && st->voicePlaying.load(std::memory_order_relaxed)) {
            if (st->voiceGapSamples > 0) {
                --st->voiceGapSamples;
                hasVoice = true;
            } else if (st->voiceCursor < st->voiceSamples.size()) {
                voiceSig = st->voiceSamples[st->voiceCursor++];
                hasVoice = true;
            } else if (!st->voiceQueue.empty()) {
                st->voiceSamples = std::move(st->voiceQueue.front());
                st->voiceQueue.pop_front();
                st->voiceCursor = 0;
                st->voiceGapSamples = static_cast<size_t>(sr * 0.35f);
                st->voiceDurationSec.store(static_cast<float>(st->voiceSamples.size()) * invSr, std::memory_order_relaxed);
                st->voiceProgress.store(0.0f, std::memory_order_relaxed);
                hasVoice = true;
            } else {
                st->voicePlaying.store(false, std::memory_order_relaxed);
                st->voiceProgress.store(1.0f, std::memory_order_relaxed);
            }
        }

        // Smooth voice amplitude follower (fast attack, natural speech release) for waveform bars
        const float absV = std::abs(voiceSig);
        const float envRate = (absV > st->smoothVoiceEnv) ? 65.0f : 14.0f;
        st->smoothVoiceEnv += (absV - st->smoothVoiceEnv) * (1.0f - std::exp(-invSr * envRate));

        const float targetDuck = hasVoice ? 0.22f : 1.0f;
        const float duckRate = hasVoice ? 14.0f : 5.5f;
        st->smoothVoiceDuck += (targetDuck - st->smoothVoiceDuck) * (1.0f - std::exp(-invSr * duckRate));

        // Duck continuous ambient beds AND heavy booms/thunder so dialogue is never drowned out
        const float ambientDucked = (surfSig + rumble + sizzle + breathSig + drumSig) * st->smoothVoiceDuck;
        const float heavySfxDuck = hasVoice ? 0.42f : 1.0f;
        const float sfx = ambientDucked + (boomSig + thunderSig) * heavySfxDuck
                        + chimeSig + snapSig + shatterSig + reactSig + commSig;
        const float voiceGain = std::clamp(st->smoothMasterVol * 1.38f, 0.0f, 1.02f);
        const float mixL = (musL * st->smoothVoiceDuck + sfx) * st->smoothMasterVol + voiceSig * voiceGain;
        const float mixR = (musR * st->smoothVoiceDuck + sfx) * st->smoothMasterVol + voiceSig * voiceGain;

        out[i * 2 + 0] = std::tanh(mixL);
        out[i * 2 + 1] = std::tanh(mixR);
    }

    // Publish buffer-end voice meter & progress atomics once per callback
    st->voiceLevel.store(std::clamp(st->smoothVoiceEnv * 2.6f, 0.0f, 1.0f), std::memory_order_relaxed);
    if (voiceLocked && st->voicePlaying.load(std::memory_order_relaxed) && !st->voiceSamples.empty()) {
        float prog = static_cast<float>(st->voiceCursor) / static_cast<float>(st->voiceSamples.size());
        st->voiceProgress.store(std::clamp(prog, 0.0f, 1.0f), std::memory_order_relaxed);
    }
}

bool AudioEngine::Initialize(bool headless) {
    if (headless) {
        Logger::Instance().Info("AudioEngine skipped in --headless mode");
        return true;
    }

    impl_ = new Impl();
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format   = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate        = 48000;
    cfg.dataCallback      = AudioEngine::Impl::DataCallback;
    cfg.pUserData         = impl_;

    if (ma_device_init(nullptr, &cfg, &impl_->device) != MA_SUCCESS) {
        Logger::Instance().Warn("miniaudio playback device unavailable; continuing muted");
        delete impl_;
        impl_ = nullptr;
        return false;
    }
    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        ma_device_uninit(&impl_->device);
        delete impl_;
        impl_ = nullptr;
        return false;
    }
    running_ = true;
    Logger::Instance().Info("Procedural miniaudio music & soundscape started (48 kHz stereo)");
    return true;
}

void AudioEngine::Shutdown() {
    if (impl_) {
        if (running_) {
            ma_device_uninit(&impl_->device);
        }
        delete impl_;
        impl_ = nullptr;
    }
    running_ = false;
}

void AudioEngine::UpdateTelemetry(const AudioTelemetry& t) noexcept {
    if (!impl_) return;
    impl_->lava.store(std::clamp(t.lavaIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->steam.store(std::clamp(t.steamIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->tsunami.store(std::clamp(t.tsunamiIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->rain.store(std::clamp(t.rainIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->breath.store(t.breathMode, std::memory_order_relaxed);
    impl_->breathMat.store(t.breathMaterial, std::memory_order_relaxed);
    impl_->breathFill.store(t.breathFill, std::memory_order_relaxed);
    impl_->shamanDrum.store(t.shamanDrumIntensity, std::memory_order_relaxed);
    impl_->surf.store(std::clamp(t.surfIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->combat.store(std::clamp(t.combatIntensity, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->musicMode.store(std::clamp(t.musicMode, 0, 2), std::memory_order_relaxed);
    impl_->musicVolume.store(std::clamp(t.musicVolume, 0.0f, 1.0f), std::memory_order_relaxed);
    impl_->volume.store(std::clamp(t.masterVolume, 0.0f, 1.0f), std::memory_order_relaxed);
}

void AudioEngine::TriggerChime(bool victoryChord) noexcept {
    if (!running_ || !impl_) return;
    impl_->chimeTrigger.store(victoryChord ? 2 : 1, std::memory_order_relaxed);
}

void AudioEngine::TriggerImpactBoom() noexcept {
    if (!running_ || !impl_) return;
    impl_->boomTrigger.store(1, std::memory_order_relaxed);
}

void AudioEngine::TriggerLaserSnap() noexcept {
    if (!running_ || !impl_) return;
    impl_->snapTrigger.store(1, std::memory_order_relaxed);
}

void AudioEngine::TriggerEnemyShatter() noexcept {
    if (!running_ || !impl_) return;
    impl_->shatterTrigger.store(1, std::memory_order_relaxed);
}

void AudioEngine::TriggerReactionPulse(int kind) noexcept {
    if (!running_ || !impl_) return;
    impl_->reactionTrigger.store(std::clamp(kind, 0, 2), std::memory_order_relaxed);
}

void AudioEngine::TriggerThunder() noexcept {
    if (!running_ || !impl_) return;
    impl_->thunderTrigger.store(1, std::memory_order_relaxed);
}

void AudioEngine::TriggerCommBeep(bool urgent) noexcept {
    if (!running_ || !impl_) return;
    impl_->commTrigger.store(urgent ? 2 : 1, std::memory_order_relaxed);
}

bool AudioEngine::PlayVoiceWav(const std::string& filename) {
    if (!running_ || !impl_) return false;
    if (filename.empty()) {
        StopVoice();
        return false;
    }
    const auto resolved = ResolveVoiceWavPath(filename);
    if (resolved.empty()) {
        StopVoice();
        Logger::Instance().Warn("AudioEngine::PlayVoiceWav: missing file " + filename);
        return false;
    }

    const uint32_t devRate = (impl_->device.sampleRate > 1000u) ? impl_->device.sampleRate : 48000u;
    std::vector<float> resampled;
    if (!DecodeVoiceWavMono(resolved, devRate, resampled)) {
        StopVoice();
        Logger::Instance().Warn("AudioEngine::PlayVoiceWav: invalid or unreadable WAV " + resolved.string());
        return false;
    }

    const float durSec = static_cast<float>(resampled.size()) / static_cast<float>(devRate);
    {
        std::lock_guard<std::mutex> lk(impl_->voiceMutex);
        impl_->voiceQueue.clear();
        impl_->voiceSamples = std::move(resampled);
        impl_->voiceCursor = 0;
        impl_->voiceGapSamples = 0;
        impl_->voiceDurationSec.store(durSec, std::memory_order_relaxed);
        impl_->voiceProgress.store(0.0f, std::memory_order_relaxed);
        impl_->voicePlaying.store(true, std::memory_order_release);
    }
    return true;
}

bool AudioEngine::QueueVoiceWav(const std::string& filename) {
    if (!running_ || !impl_ || filename.empty()) return false;
    if (!IsVoicePlaying()) {
        return PlayVoiceWav(filename);
    }
    const auto resolved = ResolveVoiceWavPath(filename);
    if (resolved.empty()) {
        Logger::Instance().Warn("AudioEngine::QueueVoiceWav: missing file " + filename);
        return false;
    }
    const uint32_t devRate = (impl_->device.sampleRate > 1000u) ? impl_->device.sampleRate : 48000u;
    std::vector<float> resampled;
    if (!DecodeVoiceWavMono(resolved, devRate, resampled)) {
        Logger::Instance().Warn("AudioEngine::QueueVoiceWav: invalid WAV " + resolved.string());
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(impl_->voiceMutex);
        if (!impl_->voicePlaying.load(std::memory_order_relaxed)) {
            impl_->voiceSamples = std::move(resampled);
            impl_->voiceCursor = 0;
            impl_->voiceGapSamples = 0;
            impl_->voiceDurationSec.store(static_cast<float>(impl_->voiceSamples.size()) / static_cast<float>(devRate), std::memory_order_relaxed);
            impl_->voiceProgress.store(0.0f, std::memory_order_relaxed);
            impl_->voicePlaying.store(true, std::memory_order_release);
        } else if (impl_->voiceQueue.size() < 3) {
            impl_->voiceQueue.push_back(std::move(resampled));
        }
    }
    return true;
}

void AudioEngine::StopVoice() noexcept {
    if (!impl_) return;
    impl_->voicePlaying.store(false, std::memory_order_release);
    impl_->voiceLevel.store(0.0f, std::memory_order_relaxed);
    impl_->voiceProgress.store(1.0f, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(impl_->voiceMutex);
    impl_->voiceSamples.clear();
    impl_->voiceQueue.clear();
    impl_->voiceCursor = 0;
    impl_->voiceGapSamples = 0;
}

bool AudioEngine::IsVoicePlaying() const noexcept {
    return impl_ && impl_->voicePlaying.load(std::memory_order_relaxed);
}

float AudioEngine::VoiceLevel() const noexcept {
    return impl_ ? impl_->voiceLevel.load(std::memory_order_relaxed) : 0.0f;
}

float AudioEngine::VoiceProgress() const noexcept {
    return impl_ ? impl_->voiceProgress.load(std::memory_order_relaxed) : 1.0f;
}

float AudioEngine::VoiceDurationSec() const noexcept {
    return impl_ ? impl_->voiceDurationSec.load(std::memory_order_relaxed) : 0.0f;
}

} // namespace primordia::audio
