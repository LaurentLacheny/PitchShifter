#include "MultimodeFilter.h"

#include <cmath>
#include <algorithm>

void MultimodeFilter::init(float sampleRate)
{
    sampleRate_ = sampleRate;
    computeCoeffs();
}

void MultimodeFilter::setParams(float cutoffHz, float q, FilterMode mode)
{
    cutoffHz_ = std::clamp(cutoffHz, 20.0f, sampleRate_ * 0.49f);
    q_        = std::clamp(q, 0.1f, 20.0f);
    mode_     = mode;
    computeCoeffs();
}

void MultimodeFilter::computeCoeffs()
{
    const float w0    = 2.0f * PS_PI * cutoffHz_ / sampleRate_;
    const float cosW  = std::cos(w0);
    const float sinW  = std::sin(w0);
    const float alpha = sinW / (2.0f * q_);

    float b0, b1, b2;

    switch (mode_) {
        case FilterMode::HighPass:
            b0 =  (1.0f + cosW) * 0.5f;
            b1 = -(1.0f + cosW);
            b2 =  (1.0f + cosW) * 0.5f;
            break;
        case FilterMode::BandPass:
            b0 =  sinW * 0.5f;
            b1 =  0.0f;
            b2 = -sinW * 0.5f;
            break;
        case FilterMode::LowPass:
        default:
            b0 = (1.0f - cosW) * 0.5f;
            b1 =  1.0f - cosW;
            b2 = (1.0f - cosW) * 0.5f;
            break;
    }

    const float a0 = 1.0f + alpha;
    const float a1 = -2.0f * cosW;
    const float a2 =  1.0f - alpha;

    // Normalise so that a0 = 1
    b0_ = b0 / a0;
    b1_ = b1 / a0;
    b2_ = b2 / a0;
    a1_ = a1 / a0;
    a2_ = a2 / a0;
}

float MultimodeFilter::process(float x)
{
    const float y = b0_ * x + b1_ * x1_ + b2_ * x2_ - a1_ * y1_ - a2_ * y2_;
    x2_ = x1_;  x1_ = x;
    y2_ = y1_;  y1_ = y;
    return y;
}

void MultimodeFilter::processBlock(float* samples, int count)
{
    for (int i = 0; i < count; ++i)
        samples[i] = process(samples[i]);
}

void MultimodeFilter::reset()
{
    x1_ = x2_ = y1_ = y2_ = 0.0f;
}
