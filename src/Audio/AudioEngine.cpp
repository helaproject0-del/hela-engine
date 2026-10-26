#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "AudioEngine.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <random>

namespace Hela {

struct AudioEngine::Impl {
    ma_engine engine;
    bool initialized = false;

    // Audio Buffers
    std::vector<float> fireSamples;
    ma_audio_buffer fireBuffer;
    ma_sound fireSounds[4];

    std::vector<float> relicSamples;
    ma_audio_buffer relicBuffer;
    ma_sound relicSound;

    std::vector<float> windSamples;
    ma_audio_buffer windBuffer;
    ma_sound windSound;

    std::vector<float> footstepCobbleSamples;
    ma_audio_buffer footstepCobbleBuffer;
    ma_sound footstepCobbleSound;

    std::vector<float> footstepMarbleSamples;
    ma_audio_buffer footstepMarbleBuffer;
    ma_sound footstepMarbleSound;

    std::vector<float> footstepWoodSamples;
    ma_audio_buffer footstepWoodBuffer;
    ma_sound footstepWoodSound;

    std::vector<float> footstepGrassSamples;
    ma_audio_buffer footstepGrassBuffer;
    ma_sound footstepGrassSound;

    std::vector<float> footstepMetalSamples;
    ma_audio_buffer footstepMetalBuffer;
    ma_sound footstepMetalSound;

    std::vector<float> landingThudSamples;
    ma_audio_buffer landingThudBuffer;
    ma_sound landingThudSound;

    // Interactive Gameplay SFX
    std::vector<float> igniteSamples;
    ma_audio_buffer igniteBuffer;
    ma_sound igniteSound;

    std::vector<float> extinguishSamples;
    ma_audio_buffer extinguishBuffer;
    ma_sound extinguishSound;

    std::vector<float> relicChimeSamples;
    ma_audio_buffer relicChimeBuffer;
    ma_sound relicChimeSound;

    // Combat Spell SFX
    std::vector<float> spellCastSamples;
    ma_audio_buffer spellCastBuffer;
    ma_sound spellCastSound;

    std::vector<float> spellImpactSamples;
    ma_audio_buffer spellImpactBuffer;
    ma_sound spellImpactSound;

    // Destructible & Combat Target Hit SFX
    std::vector<float> urnShatterSamples;
    ma_audio_buffer urnShatterBuffer;
    ma_sound urnShatterSound;

    std::vector<float> dummyHitSamples;
    ma_audio_buffer dummyHitBuffer;
    ma_sound dummyHitSound;

    std::vector<float> dummyCritSamples;
    ma_audio_buffer dummyCritBuffer;
    ma_sound dummyCritSound;

    bool brazierLitState[4] = {true, true, true, true};
    Vec3 relicPos = {0.0f, 1.4f, 0.0f};

    std::mt19937 rng{1337};
};

AudioEngine::AudioEngine() : m_Impl(std::make_unique<Impl>()) {}

AudioEngine::~AudioEngine() {
    Shutdown();
}

static std::vector<float> SynthesizeFireLoop(size_t sampleRate, float durationSeconds) {
    size_t totalSamples = static_cast<size_t>(sampleRate * durationSeconds);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(42);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    std::uniform_real_distribution<float> popDis(0.0f, 1.0f);

    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f; // Pink noise filter states

    for (size_t i = 0; i < totalSamples; ++i) {
        float white = noiseDis(gen);
        // Pink noise generator for low rumbling flame body
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        float pink = (b0 + b1 + b2 + white * 0.1848f) * 0.08f;

        // Random burning embers crackle and snap transients
        float crackle = 0.0f;
        if (popDis(gen) < 0.00065f) {
            crackle = noiseDis(gen) * 0.75f;
        }

        samples[i] = std::clamp(pink + crackle, -1.0f, 1.0f);
    }

    // Cross-fade boundary (2000 samples) for 100% seamless looping
    size_t fadeLen = 2000;
    for (size_t i = 0; i < fadeLen; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(fadeLen);
        samples[i] = samples[i] * t + samples[totalSamples - fadeLen + i] * (1.0f - t);
    }

    return samples;
}

static std::vector<float> SynthesizeRelicHum(size_t sampleRate, float durationSeconds) {
    size_t totalSamples = static_cast<size_t>(sampleRate * durationSeconds);
    std::vector<float> samples(totalSamples, 0.0f);

    const float twoPi = 6.2831853f;
    float f1 = 110.0f; // Fundamental A2
    float f2 = 220.0f; // Octave A3
    float f3 = 330.0f; // Fifth E4

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float beat = std::sin(twoPi * 0.45f * t) * 0.15f + 0.85f; // Binaural slow pulse

        float s1 = std::sin(twoPi * f1 * t) * 0.45f;
        float s2 = std::sin(twoPi * f2 * t) * 0.25f;
        float s3 = std::sin(twoPi * f3 * t) * 0.12f;

        samples[i] = (s1 + s2 + s3) * beat * 0.65f;
    }

    // Seamless loop cross-fade
    size_t fadeLen = 2000;
    for (size_t i = 0; i < fadeLen; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(fadeLen);
        samples[i] = samples[i] * t + samples[totalSamples - fadeLen + i] * (1.0f - t);
    }

    return samples;
}

static std::vector<float> SynthesizeWindLoop(size_t sampleRate, float durationSeconds) {
    size_t totalSamples = static_cast<size_t>(sampleRate * durationSeconds);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(101);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);

    float lowPass = 0.0f;
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float white = noiseDis(gen);

        // Dynamic band-pass filter cutoffs modulating like howling gusts
        float swell = (std::sin(twoPi * 0.25f * t) * 0.35f + std::sin(twoPi * 0.65f * t) * 0.20f + 0.65f);
        lowPass = lowPass * 0.94f + white * 0.06f;

        samples[i] = lowPass * swell * 0.65f;
    }

    // Seamless loop cross-fade
    size_t fadeLen = 2500;
    for (size_t i = 0; i < fadeLen; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(fadeLen);
        samples[i] = samples[i] * t + samples[totalSamples - fadeLen + i] * (1.0f - t);
    }

    return samples;
}

static std::vector<float> SynthesizeFootstepCobblestone(size_t sampleRate) {
    float duration = 0.12f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(771);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 46.0f);
        float thud = std::sin(twoPi * 115.0f * (1.0f - t * 4.0f) * t) * 0.70f;
        float crispGrit = noiseDis(gen) * 0.45f;
        samples[i] = std::clamp((thud + crispGrit) * env * 0.85f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeFootstepMarble(size_t sampleRate) {
    float duration = 0.13f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(772);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 52.0f);
        float click = (t < 0.005f) ? (noiseDis(gen) * 0.90f) : 0.0f;
        float solidThump = std::sin(twoPi * 145.0f * (1.0f - t * 3.5f) * t) * 0.65f;
        float stoneChirp = std::sin(twoPi * 1180.0f * t) * std::exp(-t * 90.0f) * 0.28f;
        samples[i] = std::clamp((solidThump + click + stoneChirp) * env * 0.90f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeFootstepWood(size_t sampleRate) {
    float duration = 0.15f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(773);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 32.0f);
        float wood1 = std::sin(twoPi * 175.0f * (1.0f - t * 2.0f) * t) * 0.65f;
        float wood2 = std::sin(twoPi * 360.0f * t) * 0.28f;
        float scuff = noiseDis(gen) * 0.25f;
        samples[i] = std::clamp((wood1 + wood2 + scuff) * env * 0.92f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeFootstepGrass(size_t sampleRate) {
    float duration = 0.14f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(774);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 35.0f);
        float softThud = std::sin(twoPi * 75.0f * t) * 0.40f;
        float rustle = noiseDis(gen) * 0.60f;
        samples[i] = std::clamp((softThud + rustle) * env * 0.82f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeFootstepMetal(size_t sampleRate) {
    float duration = 0.17f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(775);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 26.0f);
        float ironThud = std::sin(twoPi * 220.0f * t) * 0.50f;
        float ping1 = std::sin(twoPi * 920.0f * t) * 0.30f * std::exp(-t * 35.0f);
        float ping2 = std::sin(twoPi * 1840.0f * t) * 0.20f * std::exp(-t * 45.0f);
        float clank = (t < 0.008f) ? (noiseDis(gen) * 0.70f) : 0.0f;
        samples[i] = std::clamp((ironThud + ping1 + ping2 + clank) * env * 0.88f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeLandingThud(size_t sampleRate) {
    float duration = 0.32f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(776);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 14.0f);
        float freq = 32.0f + 33.0f * std::exp(-t * 18.0f);
        float subThud = std::sin(twoPi * freq * t) * 0.85f;
        float floorImpact = noiseDis(gen) * std::exp(-t * 40.0f) * 0.55f;
        samples[i] = std::clamp((subThud + floorImpact) * env * 0.98f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeIgniteWhoosh(size_t sampleRate) {
    float duration = 0.70f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(888);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = (t < 0.05f) ? (t / 0.05f) : std::exp(-(t - 0.05f) * 6.5f);
        float freq = 60.0f + 160.0f * std::exp(-t * 9.0f);
        float whoosh = std::sin(twoPi * freq * t);
        float crackle = noiseDis(gen) * 0.45f;
        samples[i] = std::clamp((whoosh * 0.65f + crackle) * env * 0.90f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeExtinguishHiss(size_t sampleRate) {
    float duration = 0.60f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(999);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);

    float lowPass = 0.0f;
    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float env = std::exp(-t * 7.5f);
        float white = noiseDis(gen);
        float filterCoeff = std::max(0.08f * (1.0f - t * 1.2f), 0.015f);
        lowPass = lowPass * (1.0f - filterCoeff) + white * filterCoeff;
        samples[i] = std::clamp(lowPass * env * 2.8f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeRelicChime(size_t sampleRate) {
    float duration = 2.4f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    const float twoPi = 6.2831853f;

    float freqs[5] = { 293.66f, 369.99f, 440.00f, 587.33f, 659.25f };
    float weights[5] = { 0.35f, 0.25f, 0.22f, 0.18f, 0.10f };
    float decayRates[5] = { 2.2f, 2.5f, 2.8f, 3.2f, 4.0f };

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float shimmer = 1.0f + 0.08f * std::sin(twoPi * 6.0f * t);

        float sum = 0.0f;
        for (int k = 0; k < 5; ++k) {
            float env = std::exp(-t * decayRates[k]);
            sum += std::sin(twoPi * freqs[k] * t) * weights[k] * env;
        }

        samples[i] = std::clamp(sum * shimmer * 0.90f, -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeSpellCast(size_t sampleRate) {
    float duration = 0.22f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    const float twoPi = 6.2831853f;

    std::mt19937 gen(777);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);

    float phase1 = 0.0f;
    float phase2 = 0.0f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);

        // Exponential frequency drop from 1600 Hz down to 240 Hz
        float freq = 240.0f + 1360.0f * std::exp(-t * 22.0f);
        float dt = 1.0f / static_cast<float>(sampleRate);

        phase1 += twoPi * freq * dt;
        phase2 += twoPi * (freq * 2.05f) * dt;

        // Fast attack (4ms) followed by snappy exponential decay
        float attack = std::min(t / 0.005f, 1.0f);
        float env = attack * std::exp(-t * 14.0f);

        // Cyber tone with resonant harmonic
        float tone = std::sin(phase1) * 0.70f + std::sin(phase2) * 0.30f;

        // Plasma discharge air hiss
        float noise = noiseDis(gen) * std::exp(-t * 18.0f) * 0.35f;

        float combined = (tone + noise) * env;
        samples[i] = std::clamp(std::tanh(combined * 1.6f), -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeSpellImpact(size_t sampleRate) {
    float duration = 0.38f;
    size_t totalSamples = static_cast<size_t>(sampleRate * duration);
    std::vector<float> samples(totalSamples, 0.0f);
    const float twoPi = 6.2831853f;

    std::mt19937 gen(888);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);

    float phase = 0.0f;
    float filteredNoise = 0.0f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float dt = 1.0f / static_cast<float>(sampleRate);

        // Sub-bass detonation thump (120 Hz -> 38 Hz)
        float thudFreq = 38.0f + 82.0f * std::exp(-t * 24.0f);
        phase += twoPi * thudFreq * dt;

        float attack = std::min(t / 0.003f, 1.0f);
        float thudEnv = attack * std::exp(-t * 12.0f);
        float thud = std::sin(phase) * thudEnv * 0.85f;

        // High frequency electrical spark crackle / shatter
        float white = noiseDis(gen);
        filteredNoise = filteredNoise * 0.75f + white * 0.25f;
        float crackleEnv = attack * std::exp(-t * 9.0f);
        float crackle = (white > 0.6f ? white * 1.4f : filteredNoise) * crackleEnv * 0.55f;

        float combined = thud + crackle;
        samples[i] = std::clamp(std::tanh(combined * 1.5f), -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeUrnShatter(size_t sampleRate) {
    const float durationSeconds = 0.65f;
    size_t totalSamples = static_cast<size_t>(sampleRate * durationSeconds);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(777);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    float phaseRing1 = 0.0f;
    float phaseRing2 = 0.0f;
    float phaseRing3 = 0.0f;
    float phaseThump = 0.0f;
    float filteredNoise = 0.0f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float dt = 1.0f / static_cast<float>(sampleRate);

        // Initial transient snap / crack (< 0.003s attack, fast decay)
        float snapEnv = std::exp(-t * 35.0f);
        float white = noiseDis(gen);
        filteredNoise = filteredNoise * 0.7f + white * 0.3f;
        float snap = (white * 0.7f + filteredNoise * 0.3f) * snapEnv * 0.9f;

        // Ceramic resonant chime / tinks (characteristic ceramic plate/pot fracture ring)
        phaseRing1 += twoPi * 2450.0f * dt;
        phaseRing2 += twoPi * 1780.0f * dt;
        phaseRing3 += twoPi * 3320.0f * dt;
        float ringEnv = std::exp(-t * 14.0f);
        float ceramicRing = (std::sin(phaseRing1) * 0.45f +
                             std::sin(phaseRing2) * 0.35f +
                             std::sin(phaseRing3) * 0.20f) * ringEnv;

        // Low clay pottery fracture thump
        phaseThump += twoPi * (90.0f + 60.0f * std::exp(-t * 20.0f)) * dt;
        float thumpEnv = std::exp(-t * 18.0f);
        float thump = std::sin(phaseThump) * thumpEnv * 0.65f;

        // Granular pebble / ceramic shards falling clatter after 0.05s
        float clatter = 0.0f;
        if (t > 0.05f && t < 0.45f) {
            float clatterEnv = std::sin((t - 0.05f) / 0.40f * 3.14159f);
            if (std::abs(white) > 0.88f) {
                clatter = white * clatterEnv * 0.45f;
            }
        }

        float combined = snap + ceramicRing + thump + clatter;
        samples[i] = std::clamp(std::tanh(combined * 1.6f), -1.0f, 1.0f);
    }
    return samples;
}

static std::vector<float> SynthesizeDummyHit(size_t sampleRate, bool isCrit) {
    const float durationSeconds = 0.45f;
    size_t totalSamples = static_cast<size_t>(sampleRate * durationSeconds);
    std::vector<float> samples(totalSamples, 0.0f);
    std::mt19937 gen(isCrit ? 999 : 555);
    std::uniform_real_distribution<float> noiseDis(-1.0f, 1.0f);
    const float twoPi = 6.2831853f;

    float phaseWood1 = 0.0f;
    float phaseWood2 = 0.0f;
    float phaseThud = 0.0f;
    float phaseCritChime = 0.0f;
    float filteredNoise = 0.0f;

    float fundFreq = isCrit ? 240.0f : 160.0f;
    float overtone = fundFreq * 2.3f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float dt = 1.0f / static_cast<float>(sampleRate);

        // Solid wood impact transient
        float attack = std::min(t / 0.002f, 1.0f);
        float snapEnv = attack * std::exp(-t * 28.0f);
        float white = noiseDis(gen);
        filteredNoise = filteredNoise * 0.6f + white * 0.4f;
        float woodSnap = filteredNoise * snapEnv * (isCrit ? 1.0f : 0.75f);

        // Resonant wood cavity knock
        phaseWood1 += twoPi * fundFreq * dt;
        phaseWood2 += twoPi * overtone * dt;
        float woodEnv = std::exp(-t * (isCrit ? 12.0f : 16.0f));
        float woodKnock = (std::sin(phaseWood1) * 0.65f + std::sin(phaseWood2) * 0.35f) * woodEnv;

        // Sub-bass heavy thump
        phaseThud += twoPi * (65.0f * std::exp(-t * 15.0f) + 40.0f) * dt;
        float thudEnv = std::exp(-t * 14.0f);
        float thud = std::sin(phaseThud) * thudEnv * 0.70f;

        // For critical hits: add high crystalline / arcane resonant harmonic chime
        float critChime = 0.0f;
        if (isCrit) {
            phaseCritChime += twoPi * 1880.0f * dt;
            critChime = std::sin(phaseCritChime) * std::exp(-t * 9.0f) * 0.5f;
        }

        float combined = woodSnap + woodKnock + thud + critChime;
        samples[i] = std::clamp(std::tanh(combined * 1.5f), -1.0f, 1.0f);
    }
    return samples;
}

bool AudioEngine::Initialize() {
    ma_result result = ma_engine_init(nullptr, &m_Impl->engine);
    if (result != MA_SUCCESS) {
        std::cerr << "[HELA ERROR] Failed to initialize miniaudio engine! Code: " << result << std::endl;
        return false;
    }

    const size_t sampleRate = 44100;

    // 1. Synthesize Procedural Waveforms (Zero-dependency, runs anywhere!)
    m_Impl->fireSamples = SynthesizeFireLoop(sampleRate, 3.5f);
    m_Impl->relicSamples = SynthesizeRelicHum(sampleRate, 3.0f);
    m_Impl->windSamples = SynthesizeWindLoop(sampleRate, 4.0f);
    m_Impl->footstepCobbleSamples = SynthesizeFootstepCobblestone(sampleRate);
    m_Impl->footstepMarbleSamples = SynthesizeFootstepMarble(sampleRate);
    m_Impl->footstepWoodSamples   = SynthesizeFootstepWood(sampleRate);
    m_Impl->footstepGrassSamples  = SynthesizeFootstepGrass(sampleRate);
    m_Impl->footstepMetalSamples  = SynthesizeFootstepMetal(sampleRate);
    m_Impl->landingThudSamples    = SynthesizeLandingThud(sampleRate);
    m_Impl->igniteSamples = SynthesizeIgniteWhoosh(sampleRate);
    m_Impl->extinguishSamples = SynthesizeExtinguishHiss(sampleRate);
    m_Impl->relicChimeSamples = SynthesizeRelicChime(sampleRate);
    m_Impl->spellCastSamples = SynthesizeSpellCast(sampleRate);
    m_Impl->spellImpactSamples = SynthesizeSpellImpact(sampleRate);
    m_Impl->urnShatterSamples = SynthesizeUrnShatter(sampleRate);
    m_Impl->dummyHitSamples = SynthesizeDummyHit(sampleRate, false);
    m_Impl->dummyCritSamples = SynthesizeDummyHit(sampleRate, true);

    // Helper to init audio buffer and sound
    auto initBuffer = [&](std::vector<float>& data, ma_audio_buffer& buf, ma_sound& snd, bool spatial, bool loop) {
        ma_audio_buffer_config bufConfig = ma_audio_buffer_config_init(
            ma_format_f32,
            1, // mono for perfect 3D spatialization
            data.size(),
            data.data(),
            nullptr
        );
        ma_audio_buffer_init(&bufConfig, &buf);

        ma_sound_init_from_data_source(&m_Impl->engine, &buf, 0, nullptr, &snd);
        ma_sound_set_spatialization_enabled(&snd, spatial ? MA_TRUE : MA_FALSE);
        ma_sound_set_looping(&snd, loop ? MA_TRUE : MA_FALSE);
        if (spatial) {
            ma_sound_set_min_distance(&snd, 1.2f);
            ma_sound_set_max_distance(&snd, 16.0f);
            ma_sound_set_attenuation_model(&snd, ma_attenuation_model_inverse);
        }
    };

    // 2. Initialize 4 3D Spatial Braziers
    static const Vec3 braziers[4] = {
        {-3.6f, 0.85f, -3.6f},
        { 3.6f, 0.85f, -3.6f},
        {-3.6f, 0.85f,  3.6f},
        { 3.6f, 0.85f,  3.6f}
    };

    ma_audio_buffer_config fireConfig = ma_audio_buffer_config_init(
        ma_format_f32, 1, m_Impl->fireSamples.size(), m_Impl->fireSamples.data(), nullptr
    );
    ma_audio_buffer_init(&fireConfig, &m_Impl->fireBuffer);

    for (int i = 0; i < 4; ++i) {
        ma_sound_init_from_data_source(&m_Impl->engine, &m_Impl->fireBuffer, 0, nullptr, &m_Impl->fireSounds[i]);
        ma_sound_set_spatialization_enabled(&m_Impl->fireSounds[i], MA_TRUE);
        ma_sound_set_position(&m_Impl->fireSounds[i], braziers[i].x, braziers[i].y, braziers[i].z);
        ma_sound_set_min_distance(&m_Impl->fireSounds[i], 1.2f);
        ma_sound_set_max_distance(&m_Impl->fireSounds[i], 15.0f);
        ma_sound_set_attenuation_model(&m_Impl->fireSounds[i], ma_attenuation_model_inverse);
        ma_sound_set_looping(&m_Impl->fireSounds[i], MA_TRUE);
        ma_sound_set_volume(&m_Impl->fireSounds[i], 0.75f);
        ma_sound_start(&m_Impl->fireSounds[i]);
    }

    // 3. Initialize 3D Spatial Cyber Relic Hum
    initBuffer(m_Impl->relicSamples, m_Impl->relicBuffer, m_Impl->relicSound, true, true);
    ma_sound_set_position(&m_Impl->relicSound, 0.0f, 1.4f, 0.0f);
    ma_sound_set_min_distance(&m_Impl->relicSound, 1.0f);
    ma_sound_set_max_distance(&m_Impl->relicSound, 12.0f);
    ma_sound_set_volume(&m_Impl->relicSound, 0.65f);
    ma_sound_start(&m_Impl->relicSound);

    // 4. Initialize Atmospheric Ambient Wind
    initBuffer(m_Impl->windSamples, m_Impl->windBuffer, m_Impl->windSound, false, true);
    ma_sound_set_volume(&m_Impl->windSound, m_AmbianceVolume * 0.65f);
    ma_sound_start(&m_Impl->windSound);

    // 5. Initialize 3D Spatial Footsteps & Landings
    initBuffer(m_Impl->footstepCobbleSamples, m_Impl->footstepCobbleBuffer, m_Impl->footstepCobbleSound, true, false);
    ma_sound_set_min_distance(&m_Impl->footstepCobbleSound, 0.8f);
    ma_sound_set_max_distance(&m_Impl->footstepCobbleSound, 22.0f);

    initBuffer(m_Impl->footstepMarbleSamples, m_Impl->footstepMarbleBuffer, m_Impl->footstepMarbleSound, true, false);
    ma_sound_set_min_distance(&m_Impl->footstepMarbleSound, 0.8f);
    ma_sound_set_max_distance(&m_Impl->footstepMarbleSound, 22.0f);

    initBuffer(m_Impl->footstepWoodSamples, m_Impl->footstepWoodBuffer, m_Impl->footstepWoodSound, true, false);
    ma_sound_set_min_distance(&m_Impl->footstepWoodSound, 0.8f);
    ma_sound_set_max_distance(&m_Impl->footstepWoodSound, 22.0f);

    initBuffer(m_Impl->footstepGrassSamples, m_Impl->footstepGrassBuffer, m_Impl->footstepGrassSound, true, false);
    ma_sound_set_min_distance(&m_Impl->footstepGrassSound, 0.8f);
    ma_sound_set_max_distance(&m_Impl->footstepGrassSound, 22.0f);

    initBuffer(m_Impl->footstepMetalSamples, m_Impl->footstepMetalBuffer, m_Impl->footstepMetalSound, true, false);
    ma_sound_set_min_distance(&m_Impl->footstepMetalSound, 0.8f);
    ma_sound_set_max_distance(&m_Impl->footstepMetalSound, 22.0f);

    initBuffer(m_Impl->landingThudSamples, m_Impl->landingThudBuffer, m_Impl->landingThudSound, true, false);
    ma_sound_set_min_distance(&m_Impl->landingThudSound, 1.2f);
    ma_sound_set_max_distance(&m_Impl->landingThudSound, 25.0f);

    // 6. Initialize Gameplay Interaction Sound FX
    initBuffer(m_Impl->igniteSamples, m_Impl->igniteBuffer, m_Impl->igniteSound, true, false);
    ma_sound_set_min_distance(&m_Impl->igniteSound, 1.5f);
    ma_sound_set_max_distance(&m_Impl->igniteSound, 18.0f);
    ma_sound_set_volume(&m_Impl->igniteSound, 0.95f);

    initBuffer(m_Impl->extinguishSamples, m_Impl->extinguishBuffer, m_Impl->extinguishSound, true, false);
    ma_sound_set_min_distance(&m_Impl->extinguishSound, 1.5f);
    ma_sound_set_max_distance(&m_Impl->extinguishSound, 18.0f);
    ma_sound_set_volume(&m_Impl->extinguishSound, 0.90f);

    initBuffer(m_Impl->relicChimeSamples, m_Impl->relicChimeBuffer, m_Impl->relicChimeSound, false, false);
    ma_sound_set_volume(&m_Impl->relicChimeSound, 0.88f);

    // 7. Initialize Arcane Spell Cast & Impact Sound FX
    initBuffer(m_Impl->spellCastSamples, m_Impl->spellCastBuffer, m_Impl->spellCastSound, true, false);
    ma_sound_set_min_distance(&m_Impl->spellCastSound, 1.0f);
    ma_sound_set_max_distance(&m_Impl->spellCastSound, 25.0f);
    ma_sound_set_volume(&m_Impl->spellCastSound, 0.95f);

    initBuffer(m_Impl->spellImpactSamples, m_Impl->spellImpactBuffer, m_Impl->spellImpactSound, true, false);
    ma_sound_set_min_distance(&m_Impl->spellImpactSound, 2.0f);
    ma_sound_set_max_distance(&m_Impl->spellImpactSound, 32.0f);
    ma_sound_set_volume(&m_Impl->spellImpactSound, 1.0f);

    // 8. Initialize Destructible Urn Shatter & Target Dummy Hit Sound FX
    initBuffer(m_Impl->urnShatterSamples, m_Impl->urnShatterBuffer, m_Impl->urnShatterSound, true, false);
    ma_sound_set_min_distance(&m_Impl->urnShatterSound, 2.0f);
    ma_sound_set_max_distance(&m_Impl->urnShatterSound, 30.0f);
    ma_sound_set_volume(&m_Impl->urnShatterSound, 1.0f);

    initBuffer(m_Impl->dummyHitSamples, m_Impl->dummyHitBuffer, m_Impl->dummyHitSound, true, false);
    ma_sound_set_min_distance(&m_Impl->dummyHitSound, 1.5f);
    ma_sound_set_max_distance(&m_Impl->dummyHitSound, 25.0f);
    ma_sound_set_volume(&m_Impl->dummyHitSound, 0.95f);

    initBuffer(m_Impl->dummyCritSamples, m_Impl->dummyCritBuffer, m_Impl->dummyCritSound, true, false);
    ma_sound_set_min_distance(&m_Impl->dummyCritSound, 2.0f);
    ma_sound_set_max_distance(&m_Impl->dummyCritSound, 32.0f);
    ma_sound_set_volume(&m_Impl->dummyCritSound, 1.0f);

    m_Impl->initialized = true;
    std::cout << "[HELA OK] 3D Spatial Audio Engine (miniaudio) Initialized (Footsteps, 4x Fire Braziers, Cyber Relic, Wind & Combat Spells)!" << std::endl;
    return true;
}

void AudioEngine::Update(const Camera3D& camera, float deltaTime, float timeOfDay) {
    if (!m_Impl->initialized) return;

    // 1. Update 3D Listener (Camera Ear Position, Look Direction, Up Vector)
    Vec3 listenerPos = camera.GetPosition();
    Vec3 listenerFront = camera.GetFront();
    ma_engine_listener_set_position(&m_Impl->engine, 0, listenerPos.x, listenerPos.y, listenerPos.z);
    ma_engine_listener_set_direction(&m_Impl->engine, 0, listenerFront.x, listenerFront.y, listenerFront.z);
    ma_engine_listener_set_world_up(&m_Impl->engine, 0, 0.0f, 1.0f, 0.0f);

    // 2. Modulate Wind Ambiance by Movement Speed & Altitude
    float speed = camera.GetMovementSpeed();
    float windPitch = 1.0f + speed * 0.035f;
    float windVol = m_AmbianceVolume * (0.55f + speed * 0.06f);

    // Night time has hollower whistle
    if (timeOfDay > 19.5f || timeOfDay < 5.5f) {
        windVol *= 1.25f;
        windPitch *= 0.92f;
    }

    ma_sound_set_pitch(&m_Impl->windSound, windPitch);
    ma_sound_set_volume(&m_Impl->windSound, m_Muted ? 0.0f : windVol * m_MasterVolume);
}

void AudioEngine::PlayFootstep(const Vec3& pos, SurfaceMaterial material, bool isSprinting, bool isLeftFoot) {
    if (!m_Impl->initialized) return;

    ma_sound* targetSound = nullptr;
    switch (material) {
        case SurfaceMaterial::Cobblestone: targetSound = &m_Impl->footstepCobbleSound; break;
        case SurfaceMaterial::Marble:      targetSound = &m_Impl->footstepMarbleSound; break;
        case SurfaceMaterial::Wood:        targetSound = &m_Impl->footstepWoodSound;   break;
        case SurfaceMaterial::Grass:       targetSound = &m_Impl->footstepGrassSound;  break;
        case SurfaceMaterial::Metal:       targetSound = &m_Impl->footstepMetalSound;  break;
        case SurfaceMaterial::Water:       targetSound = &m_Impl->footstepGrassSound;  break; // Splash wet squelch
    }
    if (!targetSound) return;

    // Subtle pitch micro-variation + Left/Right foot pitch difference for natural human gait
    std::uniform_real_distribution<float> microPitch(0.97f, 1.03f);
    float footMod = isLeftFoot ? 0.96f : 1.04f;
    float finalPitch = footMod * microPitch(m_Impl->rng);

    float baseVolume = isSprinting ? 0.85f : 0.60f;
    float finalVol = m_Muted ? 0.0f : baseVolume * m_SFXVolume * m_MasterVolume;

    ma_sound_set_position(targetSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(targetSound, 0);
    ma_sound_set_pitch(targetSound, finalPitch);
    ma_sound_set_volume(targetSound, finalVol);
    ma_sound_start(targetSound);
}

void AudioEngine::PlayLanding(const Vec3& pos, SurfaceMaterial material) {
    if (!m_Impl->initialized) return;

    float landVol = m_Muted ? 0.0f : 1.0f * m_SFXVolume * m_MasterVolume;

    // 1. Heavy sub-bass landing thump
    ma_sound_set_position(&m_Impl->landingThudSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->landingThudSound, 0);
    ma_sound_set_volume(&m_Impl->landingThudSound, landVol);
    ma_sound_start(&m_Impl->landingThudSound);

    // 2. Simultaneous surface impact resonance
    ma_sound* surfaceSound = nullptr;
    switch (material) {
        case SurfaceMaterial::Cobblestone: surfaceSound = &m_Impl->footstepCobbleSound; break;
        case SurfaceMaterial::Marble:      surfaceSound = &m_Impl->footstepMarbleSound; break;
        case SurfaceMaterial::Wood:        surfaceSound = &m_Impl->footstepWoodSound;   break;
        case SurfaceMaterial::Grass:       surfaceSound = &m_Impl->footstepGrassSound;  break;
        case SurfaceMaterial::Metal:       surfaceSound = &m_Impl->footstepMetalSound;  break;
        case SurfaceMaterial::Water:       surfaceSound = &m_Impl->footstepGrassSound;  break;
    }
    if (surfaceSound) {
        ma_sound_set_position(surfaceSound, pos.x, pos.y, pos.z);
        ma_sound_seek_to_pcm_frame(surfaceSound, 0);
        ma_sound_set_pitch(surfaceSound, 0.90f);
        ma_sound_set_volume(surfaceSound, landVol * 0.85f);
        ma_sound_start(surfaceSound);
    }
}

void AudioEngine::PlayBrazierIgnite(const Vec3& pos) {
    if (!m_Impl->initialized) return;
    ma_sound_set_position(&m_Impl->igniteSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->igniteSound, 0);
    ma_sound_set_volume(&m_Impl->igniteSound, m_Muted ? 0.0f : 0.95f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->igniteSound);
}

void AudioEngine::PlayBrazierExtinguish(const Vec3& pos) {
    if (!m_Impl->initialized) return;
    ma_sound_set_position(&m_Impl->extinguishSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->extinguishSound, 0);
    ma_sound_set_volume(&m_Impl->extinguishSound, m_Muted ? 0.0f : 0.90f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->extinguishSound);
}

void AudioEngine::PlayRelicCommune() {
    if (!m_Impl->initialized) return;
    ma_sound_seek_to_pcm_frame(&m_Impl->relicChimeSound, 0);
    ma_sound_set_volume(&m_Impl->relicChimeSound, m_Muted ? 0.0f : 0.90f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->relicChimeSound);
}

void AudioEngine::PlaySpellCast(const Vec3& pos, float pitch) {
    if (!m_Impl->initialized) return;
    ma_sound_set_position(&m_Impl->spellCastSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->spellCastSound, 0);
    ma_sound_set_pitch(&m_Impl->spellCastSound, std::clamp(pitch, 0.5f, 2.0f));
    ma_sound_set_volume(&m_Impl->spellCastSound, m_Muted ? 0.0f : 0.95f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->spellCastSound);
}

void AudioEngine::PlaySpellImpact(const Vec3& pos, bool hitBrazier) {
    if (!m_Impl->initialized) return;
    ma_sound_set_position(&m_Impl->spellImpactSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->spellImpactSound, 0);
    float pitch = hitBrazier ? 1.25f : (0.95f + (pos.x * 0.01f)); // subtle variance
    ma_sound_set_pitch(&m_Impl->spellImpactSound, pitch);
    ma_sound_set_volume(&m_Impl->spellImpactSound, m_Muted ? 0.0f : 1.0f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->spellImpactSound);
}

void AudioEngine::PlayUrnShatter(const Vec3& pos) {
    if (!m_Impl->initialized) return;
    ma_sound_set_position(&m_Impl->urnShatterSound, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&m_Impl->urnShatterSound, 0);
    float pitchVar = 0.96f + static_cast<float>((reinterpret_cast<uintptr_t>(&pos) % 13)) * 0.008f;
    ma_sound_set_pitch(&m_Impl->urnShatterSound, pitchVar);
    ma_sound_set_volume(&m_Impl->urnShatterSound, m_Muted ? 0.0f : 1.0f * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&m_Impl->urnShatterSound);
}

void AudioEngine::PlayDummyHit(const Vec3& pos, bool isCrit) {
    if (!m_Impl->initialized) return;
    ma_sound& snd = isCrit ? m_Impl->dummyCritSound : m_Impl->dummyHitSound;
    ma_sound_set_position(&snd, pos.x, pos.y, pos.z);
    ma_sound_seek_to_pcm_frame(&snd, 0);
    float pitchVar = 0.95f + static_cast<float>((reinterpret_cast<uintptr_t>(&pos) % 17)) * 0.007f;
    ma_sound_set_pitch(&snd, pitchVar);
    float baseVol = isCrit ? 1.05f : 0.95f;
    ma_sound_set_volume(&snd, m_Muted ? 0.0f : baseVol * m_SFXVolume * m_MasterVolume);
    ma_sound_start(&snd);
}

void AudioEngine::SetBrazierLit(int index, bool lit) {
    if (index >= 0 && index < 4) {
        m_Impl->brazierLitState[index] = lit;
        if (m_Impl->initialized) {
            float vol = (lit && !m_Muted) ? (0.75f * m_SFXVolume * m_MasterVolume) : 0.0f;
            ma_sound_set_volume(&m_Impl->fireSounds[index], vol);
        }
    }
}

void AudioEngine::SetRelicPosition(const Vec3& pos) {
    m_Impl->relicPos = pos;
    if (m_Impl->initialized) {
        ma_sound_set_position(&m_Impl->relicSound, pos.x, pos.y, pos.z);
    }
}

void AudioEngine::SetMasterVolume(float volume) {
    m_MasterVolume = std::clamp(volume, 0.0f, 1.0f);
    if (m_Impl->initialized) {
        ma_engine_set_volume(&m_Impl->engine, m_Muted ? 0.0f : m_MasterVolume);
    }
}

void AudioEngine::SetSFXVolume(float volume) {
    m_SFXVolume = std::clamp(volume, 0.0f, 1.0f);
}

void AudioEngine::SetAmbianceVolume(float volume) {
    m_AmbianceVolume = std::clamp(volume, 0.0f, 1.0f);
}

void AudioEngine::SetMuted(bool muted) {
    m_Muted = muted;
    if (m_Impl->initialized) {
        ma_engine_set_volume(&m_Impl->engine, m_Muted ? 0.0f : m_MasterVolume);
    }
}

void AudioEngine::Shutdown() {
    if (m_Impl && m_Impl->initialized) {
        ma_engine_uninit(&m_Impl->engine);
        m_Impl->initialized = false;
        std::cout << "[HELA OK] 3D Spatial Audio Engine safely shutdown." << std::endl;
    }
}

} // namespace Hela
