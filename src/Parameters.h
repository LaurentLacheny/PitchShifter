#pragma once

#include <string>
#include <cmath>

// ---- Constants ----
static constexpr float  PS_TWO_PI      = 6.28318530717958647692f;
static constexpr float  PS_PI          = 3.14159265358979323846f;
static constexpr float  SAMPLE_RATE_DEFAULT = 48000.0f;

// ---- Voice indices ----
enum Voice {
    VOICE_DRY   = 0,
    VOICE_SUB2  = 1,   // -2 octaves  (ratio = 0.25)
    VOICE_SUB1  = 2,   // -1 octave   (ratio = 0.50)
    VOICE_FIFTH = 3,   // +7 semitones (ratio = 2^(7/12) ≈ 1.4983)
    VOICE_OCT1  = 4,   // +1 octave   (ratio = 2.00)
    VOICE_OCT2  = 5,   // +2 octaves  (ratio = 4.00)
    NUM_VOICE_COUNT
};

// Pitch ratios (relative to input frequency)
static constexpr float VOICE_RATIOS[NUM_VOICE_COUNT] = {
    1.0f,                     // DRY
    0.25f,                    // -2 oct
    0.5f,                     // -1 oct
    1.4983070768766815f,      // +5th  = 2^(7/12)
    2.0f,                     // +1 oct
    4.0f,                     // +2 oct
};

// Default voice level labels (for display)
static constexpr const char* VOICE_NAMES[NUM_VOICE_COUNT] = {
    "Dry", "-2oct", "-1oct", "+5th", "+1oct", "+2oct"
};

// ---- Filter mode ----
enum class FilterMode { LowPass = 0, HighPass = 1, BandPass = 2 };

// ---- Algorithm selection ----
enum class AlgorithmType {
    PhaseVocoder = 0,  // STFT-based, best polyphony quality, ~10-40 ms latency
    ERB          = 1   // ERB-band complex BPF (ERB-PS2), near-zero latency
};

// ---- Main parameters struct ----
struct Parameters {
    // Voice levels [0..1]
    float voiceLevel[NUM_VOICE_COUNT] = { 0.8f, 0.0f, 0.5f, 0.0f, 0.5f, 0.0f };
    float masterVolume = 0.8f;

    // Attack / Swell: time in seconds [0..2]
    // 0 = no swell, signal passes through immediately
    float attackTime = 0.005f;

    // Detune amount in semitones [0..0.5] applied to pitched voices
    float detuneAmount = 0.0f;
    // Spread: blend between unison (0) and detuned (1)
    float detuneSpread = 0.5f;

    // Filter
    float      filterCutoff = 18000.0f;  // Hz  [20..20000]
    float      filterQ      = 0.707f;    // [0.1..20]
    float      filterEnvAmt = 0.0f;      // [0..1] envelope → cutoff modulation
    FilterMode filterMode   = FilterMode::LowPass;

    // Phase vocoder tuning
    int fftSize = 1024;   // power of 2 recommended
    int hopSize = 256;    // fftSize / overlapFactor (4 is a good default)

    // Algorithm selection
    AlgorithmType algorithm = AlgorithmType::PhaseVocoder;

    // Debug
    bool debugMode = false;

    // Input WAV file path
    std::string inputFile;

    // Sample rate set by AudioEngine after opening the stream
    float sampleRate = SAMPLE_RATE_DEFAULT;
};
