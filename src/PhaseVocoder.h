#pragma once

#include <vector>
#include <fftw3.h>

// -----------------------------------------------------------------------
//  PhaseVocoder
//  STFT-based pitch shifter using FFTW3 single-precision (fftwf_*).
//
//  Algorithm (per hop):
//    1. Slide input FIFO, apply Hann window, forward FFT.
//    2. Compute instantaneous frequency per analysis bin.
//    3. Remap bins to output spectrum according to pitchRatio_.
//    4. Inverse FFT + Hann window + overlap-add to output accumulator.
//    5. Return the first hopSize_ samples from the accumulator.
//
//  Latency = fftSize_ - hopSize_ samples.
// -----------------------------------------------------------------------
class PhaseVocoder {
public:
    PhaseVocoder()  = default;
    ~PhaseVocoder();

    // Non-copyable, non-movable (owns FFTW resources)
    PhaseVocoder(const PhaseVocoder&)            = delete;
    PhaseVocoder& operator=(const PhaseVocoder&) = delete;

    // Must be called before process().
    void init(int fftSize, int hopSize, float sampleRate);

    void  setPitchRatio(float ratio) { pitchRatio_ = ratio; }
    float getPitchRatio()      const { return pitchRatio_; }
    int   getHopSize()         const { return hopSize_; }
    int   getLatencySamples()  const { return fftSize_ - hopSize_; }

    // Process exactly hopSize_ input samples → hopSize_ output samples.
    // The output is delayed by getLatencySamples() samples.
    void process(const float* input, float* output);

    void reset();

private:
    void processFrame();

    int   fftSize_    = 0;
    int   hopSize_    = 0;
    int   numBins_    = 0;   // fftSize/2 + 1
    float pitchRatio_ = 1.0f;

    // FFTW resources
    float*         fftIn_    = nullptr;
    fftwf_complex* fftOut_   = nullptr;
    fftwf_complex* synthIn_  = nullptr;
    float*         synthOut_ = nullptr;
    fftwf_plan     planFwd_  {};
    fftwf_plan     planInv_  {};

    std::vector<float> window_;
    float              invNorm_ = 1.0f;  // 1 / (fftSize * OLA_normFactor)

    std::vector<float> lastPhaseIn_;  // analysis phase memory   [numBins_]
    std::vector<float> synthPhase_;   // synthesis accumulated phase [numBins_]

    std::vector<float> inputFifo_;    // sliding analysis window  [fftSize_]
    std::vector<float> outputAccum_;  // overlap-add accumulator  [fftSize_]
};
