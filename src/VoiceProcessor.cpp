#include "VoiceProcessor.h"

#include <cmath>
#include <cstring>
#include <algorithm>

// ===========================================================================
//  EnvelopeFollower
// ===========================================================================

void EnvelopeFollower::init(float sampleRate, float attackMs, float releaseMs)
{
    sampleRate_ = sampleRate;
    setAttack(attackMs);
    setRelease(releaseMs);
}

void EnvelopeFollower::setAttack(float attackMs)
{
    const float tc = attackMs / 1000.0f * sampleRate_;
    attackCoef_ = (tc > 0.0f) ? std::exp(-1.0f / tc) : 0.0f;
}

void EnvelopeFollower::setRelease(float releaseMs)
{
    const float tc = releaseMs / 1000.0f * sampleRate_;
    releaseCoef_ = (tc > 0.0f) ? std::exp(-1.0f / tc) : 0.0f;
}

float EnvelopeFollower::process(float sample)
{
    const float absVal = std::abs(sample);
    const float coef   = (absVal > level_) ? attackCoef_ : releaseCoef_;
    level_ = coef * level_ + (1.0f - coef) * absVal;
    return level_;
}

// ===========================================================================
//  VoiceProcessor
// ===========================================================================

void VoiceProcessor::init(const Parameters& params)
{
    params_     = params;
    fftSize_    = params.fftSize;
    hopSize_    = params.hopSize;
    sampleRate_ = params.sampleRate;

    // Create and initialise one PhaseVocoder per pitched voice
    for (int v = 0; v < NUM_VOICE_COUNT - 1; ++v) {
        vocoders_[v] = std::make_unique<PhaseVocoder>();
        vocoders_[v]->init(fftSize_, hopSize_, sampleRate_);
        // v=0 → VOICE_SUB2 (index 1), v=1 → VOICE_SUB1 (index 2), …
        vocoders_[v]->setPitchRatio(VOICE_RATIOS[v + 1]);
    }

    // Allocate per-voice buffers
    for (int v = 0; v < NUM_VOICE_COUNT; ++v)
        voiceBufs_[v].resize(static_cast<size_t>(hopSize_), 0.0f);

    // Filter
    filter_.init(sampleRate_);
    filter_.setParams(params.filterCutoff, params.filterQ, params.filterMode);

    // Fast envelope follower: ~1 ms attack, 200 ms release
    fastEnv_.init(sampleRate_, 1.0f, 200.0f);

    // Swell: gate+ramp – riseRate = 1 / (attackTime_s * sampleRate)
    swellLevel_    = 0.0f;
    const float att = std::max(params.attackTime, 0.001f);
    swellRiseRate_ = 1.0f / (att * sampleRate_);

    // ERB-PS2 engine (initialised regardless; used only when selected)
    erbShifter_.init(sampleRate_);
}

void VoiceProcessor::setParameters(const Parameters& params)
{
    params_ = params;
    filter_.setParams(params.filterCutoff, params.filterQ, params.filterMode);

    const float att = std::max(params.attackTime, 0.001f);
    swellRiseRate_ = 1.0f / (att * sampleRate_);
}

void VoiceProcessor::process(const float* input, float* output)
{
    // 1. Dry voice: direct copy
    std::memcpy(voiceBufs_[VOICE_DRY].data(), input,
                static_cast<size_t>(hopSize_) * sizeof(float));

    // 2. Pitched voices
    if (params_.algorithm == AlgorithmType::ERB)
    {
        // ERB-PS2: all 5 pitched voices in a single sample-by-sample pass
        erbShifter_.processBlock(input,
            voiceBufs_[VOICE_SUB2].data(),
            voiceBufs_[VOICE_SUB1].data(),
            voiceBufs_[VOICE_FIFTH].data(),
            voiceBufs_[VOICE_OCT1].data(),
            voiceBufs_[VOICE_OCT2].data(),
            hopSize_);
    }
    else
    {
        // Phase Vocoder: one PhaseVocoder instance per pitched voice
        for (int v = 0; v < NUM_VOICE_COUNT - 1; ++v)
            vocoders_[v]->process(input, voiceBufs_[v + 1].data());
    }

    // 3. Per-sample mix with swell and filter modulation
    const bool needSwell = (params_.attackTime > 0.01f);
    const bool needEnv   = (params_.filterEnvAmt > 0.001f);

    std::fill(output, output + hopSize_, 0.0f);

    for (int i = 0; i < hopSize_; ++i) {
        const float fastLvl = fastEnv_.process(input[i]);

        // Swell: gate + linear ramp
        //   • Below gate threshold  → silence detected, reset ramp to 0
        //   • Above gate threshold  → ramp rises linearly to 1 at swellRiseRate_
        float swellFactor;
        if (!needSwell) {
            swellFactor = 1.0f;
        } else {
            if (fastLvl < swellGateThresh) {
                swellLevel_ = 0.0f;   // silence → ready for next note
            } else {
                swellLevel_ = std::min(swellLevel_ + swellRiseRate_, 1.0f);
            }
            swellFactor = swellLevel_;
        }

        // Mix all voices
        float mixed = 0.0f;
        for (int v = 0; v < NUM_VOICE_COUNT; ++v) {
            float s = voiceBufs_[v][i] * params_.voiceLevel[v];
            if (v != VOICE_DRY)
                s *= swellFactor;
            mixed += s;
        }

        // Filter envelope modulation (per-sample)
        if (needEnv) {
            // Modulate cutoff upward by up to 4 octaves (×16) based on amplitude
            const float modCutoff = params_.filterCutoff
                                  * (1.0f + params_.filterEnvAmt * fastLvl * 15.0f);
            filter_.setParams(modCutoff, params_.filterQ, params_.filterMode);
        }

        output[i] = filter_.process(mixed);
    }

    // If no envelope modulation, we ran setParams per-sample above.
    // Otherwise apply a static filter pass (filter already set once in setParameters).
    // (The per-sample path handles both cases above, nothing extra needed here.)

    // 4. Master volume
    for (int i = 0; i < hopSize_; ++i)
        output[i] *= params_.masterVolume;
}
