#include "PhaseVocoder.h"

#include <cmath>
#include <cstring>
#include <algorithm>
#include <cassert>

// ---------------------------------------------------------------------------
//  Phase wrapping helper
// ---------------------------------------------------------------------------
static inline float wrapPhase(float p)
{
    constexpr float PI     = 3.14159265358979323846f;
    constexpr float TWO_PI = 6.28318530717958647692f;
    while (p >  PI) p -= TWO_PI;
    while (p < -PI) p += TWO_PI;
    return p;
}

// ---------------------------------------------------------------------------
//  Destructor
// ---------------------------------------------------------------------------
PhaseVocoder::~PhaseVocoder()
{
    if (planFwd_)  fftwf_destroy_plan(planFwd_);
    if (planInv_)  fftwf_destroy_plan(planInv_);
    if (fftIn_)    fftwf_free(fftIn_);
    if (fftOut_)   fftwf_free(fftOut_);
    if (synthIn_)  fftwf_free(synthIn_);
    if (synthOut_) fftwf_free(synthOut_);
}

// ---------------------------------------------------------------------------
//  init
// ---------------------------------------------------------------------------
void PhaseVocoder::init(int fftSize, int hopSize, float /*sampleRate*/)
{
    assert(fftSize > 0 && hopSize > 0 && hopSize <= fftSize);

    fftSize_ = fftSize;
    hopSize_ = hopSize;
    numBins_ = fftSize / 2 + 1;

    // FFTW buffers
    fftIn_    = fftwf_alloc_real(fftSize_);
    fftOut_   = fftwf_alloc_complex(numBins_);
    synthIn_  = fftwf_alloc_complex(numBins_);
    synthOut_ = fftwf_alloc_real(fftSize_);

    // Use FFTW_ESTIMATE to avoid slow planning (FFTW_MEASURE would be better
    // for production but requires a longer startup).
    planFwd_ = fftwf_plan_dft_r2c_1d(fftSize_, fftIn_, fftOut_,    FFTW_ESTIMATE);
    planInv_ = fftwf_plan_dft_c2r_1d(fftSize_, synthIn_, synthOut_, FFTW_ESTIMATE);

    // Hann window (periodic form for STFT)
    window_.resize(fftSize_);
    for (int i = 0; i < fftSize_; ++i)
        window_[i] = 0.5f * (1.0f - std::cos(
            6.28318530717958647692f * static_cast<float>(i) / static_cast<float>(fftSize_)));

    // Normalisation:
    //   FFTW IFFT output is scaled by N.
    //   Hann window applied twice (analysis + synthesis).
    //   OLA sum of Hann² with overlap R = N/H  ≈  R × 3/8.
    //   → total divisor = N × (N/H) × 3/8
    const float overlapNorm = static_cast<float>(fftSize_) /
                              static_cast<float>(hopSize_) * 0.375f;
    invNorm_ = 1.0f / (static_cast<float>(fftSize_) * overlapNorm);

    lastPhaseIn_.assign(numBins_, 0.0f);
    synthPhase_.assign(numBins_,  0.0f);
    inputFifo_.assign(fftSize_,   0.0f);   // pre-filled with zeros → latency ramp
    outputAccum_.assign(fftSize_, 0.0f);
}

// ---------------------------------------------------------------------------
//  reset
// ---------------------------------------------------------------------------
void PhaseVocoder::reset()
{
    std::fill(inputFifo_.begin(),   inputFifo_.end(),   0.0f);
    std::fill(outputAccum_.begin(), outputAccum_.end(), 0.0f);
    std::fill(lastPhaseIn_.begin(), lastPhaseIn_.end(), 0.0f);
    std::fill(synthPhase_.begin(),  synthPhase_.end(),  0.0f);
}

// ---------------------------------------------------------------------------
//  process  –  called with exactly hopSize_ samples each time
// ---------------------------------------------------------------------------
void PhaseVocoder::process(const float* input, float* output)
{
    // 1. Slide input FIFO left, append new hop
    std::memmove(inputFifo_.data(),
                 inputFifo_.data() + hopSize_,
                 static_cast<size_t>(fftSize_ - hopSize_) * sizeof(float));
    std::memcpy(inputFifo_.data() + fftSize_ - hopSize_,
                input,
                static_cast<size_t>(hopSize_) * sizeof(float));

    // 2. Phase vocoder processing
    processFrame();

    // 3. Copy first hopSize_ samples to output
    std::memcpy(output, outputAccum_.data(),
                static_cast<size_t>(hopSize_) * sizeof(float));

    // 4. Slide output accumulator left, clear the tail
    std::memmove(outputAccum_.data(),
                 outputAccum_.data() + hopSize_,
                 static_cast<size_t>(fftSize_ - hopSize_) * sizeof(float));
    std::fill(outputAccum_.data() + fftSize_ - hopSize_,
              outputAccum_.data() + fftSize_, 0.0f);
}

// ---------------------------------------------------------------------------
//  processFrame  –  one STFT frame
// ---------------------------------------------------------------------------
void PhaseVocoder::processFrame()
{
    constexpr float TWO_PI = 6.28318530717958647692f;
    const float expectedPhaseDelta =
        TWO_PI * static_cast<float>(hopSize_) / static_cast<float>(fftSize_);

    // ---- Analysis FFT ----
    for (int i = 0; i < fftSize_; ++i)
        fftIn_[i] = inputFifo_[i] * window_[i];
    fftwf_execute(planFwd_);

    // ---- Phase vocoder: compute instantaneous freq, remap bins ----
    //  We accumulate magnitude and magnitude-weighted instantaneous frequency
    //  per output bin, then build the synthesis spectrum.

    // Temporary accumulators (stack-allocated for small FFT sizes; heap for large)
    std::vector<float> synthMag (numBins_, 0.0f);
    std::vector<float> synthFreq(numBins_, 0.0f);  // magnitude-weighted sum

    for (int k = 0; k < numBins_; ++k) {
        const float re  = fftOut_[k][0];
        const float im  = fftOut_[k][1];
        const float mag = std::hypot(re, im);
        if (mag < 1e-10f) {
            lastPhaseIn_[k] = std::atan2(im, re);
            continue;
        }
        const float phase = std::atan2(im, re);

        // Instantaneous frequency (in fractional bin units)
        const float phaseDiff =
            wrapPhase(phase - lastPhaseIn_[k]
                      - static_cast<float>(k) * expectedPhaseDelta);
        const float instFreq = static_cast<float>(k) + phaseDiff / expectedPhaseDelta;
        lastPhaseIn_[k] = phase;

        // Destination output bin
        const int kOut = static_cast<int>(
            static_cast<float>(k) * pitchRatio_ + 0.5f);
        if (kOut < 0 || kOut >= numBins_) continue;

        // Accumulate (magnitude-weighted average frequency)
        synthMag [kOut] += mag;
        synthFreq[kOut] += instFreq * mag;   // will be normalised below
    }

    // ---- Build synthesis spectrum ----
    for (int k = 0; k < numBins_; ++k) {
        synthIn_[k][0] = 0.0f;
        synthIn_[k][1] = 0.0f;
    }
    for (int kOut = 0; kOut < numBins_; ++kOut) {
        const float mag = synthMag[kOut];
        if (mag < 1e-10f) continue;

        // Average instantaneous frequency for this output bin
        const float avgInstFreq = synthFreq[kOut] / mag;
        // Phase increment for synthesis
        synthPhase_[kOut] += avgInstFreq * pitchRatio_ * expectedPhaseDelta;

        synthIn_[kOut][0] = mag * std::cos(synthPhase_[kOut]);
        synthIn_[kOut][1] = mag * std::sin(synthPhase_[kOut]);
    }

    // ---- Synthesis IFFT ----
    fftwf_execute(planInv_);

    // ---- Window + overlap-add ----
    for (int i = 0; i < fftSize_; ++i)
        outputAccum_[i] += synthOut_[i] * window_[i] * invNorm_;
}
