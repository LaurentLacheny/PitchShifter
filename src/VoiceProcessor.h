#pragma once

#include "Parameters.h"
#include "PhaseVocoder.h"
#include "MultimodeFilter.h"
#include "ErbPitchShifter.h"

#include <array>
#include <memory>
#include <vector>

// -----------------------------------------------------------------------
//  EnvelopeFollower
//  Peak-follower with independent attack / release times.
// -----------------------------------------------------------------------
class EnvelopeFollower {
public:
    void init(float sampleRate, float attackMs, float releaseMs);
    void setAttack (float attackMs);
    void setRelease(float releaseMs);
    float process(float sample);
    float getLevel() const { return level_; }
    void  reset()          { level_ = 0.0f; }

private:
    float sampleRate_  = 48000.0f;
    float attackCoef_  = 0.0f;
    float releaseCoef_ = 0.99f;
    float level_       = 0.0f;
};

// -----------------------------------------------------------------------
//  VoiceProcessor
//  Orchestrates the 6 voices (DRY + 5 pitch-shifted), applies:
//    • Per-voice level
//    • Swell attack envelope (pitched voices only)
//    • Multimode filter (on the final mix)
//    • Master volume
// -----------------------------------------------------------------------
class VoiceProcessor {
public:
    // Must be called once before process().
    void init(const Parameters& params);

    // Thread-safe parameter update (may be called from the main thread
    // while process() runs on the audio thread – uses a lightweight copy).
    void setParameters(const Parameters& params);

    // Process exactly hopSize_ samples.
    // input  : mono input   [hopSize_]
    // output : mixed output [hopSize_]
    void process(const float* input, float* output);

    int getHopSize() const { return hopSize_; }

private:
    int   fftSize_    = 1024;
    int   hopSize_    = 256;
    float sampleRate_ = 48000.0f;

    // Phase vocoders for the 5 pitched voices (DRY needs none)
    // vocoders_[i] corresponds to voice index (i+1): SUB2..OCT2
    std::array<std::unique_ptr<PhaseVocoder>, NUM_VOICE_COUNT - 1> vocoders_;

    // Per-voice working buffers [hopSize_]
    std::array<std::vector<float>, NUM_VOICE_COUNT> voiceBufs_;

    MultimodeFilter filter_;

    // ERB-PS2 algorithm engine (alternative to PhaseVocoder)
    ErbPitchShifter erbShifter_;

    // Fast envelope follower (for filter modulation + gate detection)
    EnvelopeFollower fastEnv_;

    // Swell state: gate+ramp approach
    //   swellLevel_    : current swell gain [0..1], rises linearly once note detected
    //   swellRiseRate_ : per-sample increment = 1 / (attackTime * sampleRate)
    //   swellGateThresh: amplitude below which the ramp resets (≈ silence gate)
    float swellLevel_     = 0.0f;
    float swellRiseRate_  = 1.0f;
    float swellGateThresh = 0.001f;  // ~-60 dBFS

    Parameters params_;
};
