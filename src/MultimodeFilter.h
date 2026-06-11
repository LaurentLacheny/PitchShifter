#pragma once

#include "Parameters.h"

// -----------------------------------------------------------------------
//  MultimodeFilter
//  Second-order IIR biquad filter.
//  Supports: Low-pass, High-pass, Band-pass.
//  Coefficients from the Audio EQ Cookbook (R. Bristow-Johnson).
// -----------------------------------------------------------------------
class MultimodeFilter {
public:
    void init(float sampleRate);

    // Update filter parameters and recompute coefficients.
    void setParams(float cutoffHz, float q, FilterMode mode);

    // Process one sample (Direct Form I).
    float process(float x);

    // Process a block in-place.
    void processBlock(float* samples, int count);

    void reset();

private:
    void computeCoeffs();

    float      sampleRate_ = 48000.0f;
    float      cutoffHz_   = 18000.0f;
    float      q_          = 0.707f;
    FilterMode mode_       = FilterMode::LowPass;

    // Normalised biquad coefficients (a0 = 1)
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f;
    float                  a1_ = 0.0f, a2_ = 0.0f;

    // Delay registers (Direct Form I)
    float x1_ = 0.0f, x2_ = 0.0f;
    float y1_ = 0.0f, y2_ = 0.0f;
};
