#include "ErbPitchShifter.h"

// ---------------------------------------------------------------------------
//  ErbPitchShifter::init
// ---------------------------------------------------------------------------
void ErbPitchShifter::init(float sampleRate)
{
    sampleRate_ = sampleRate;
    bands_.clear();
    bands_.reserve(NUM_BANDS);
    for (int i = 0; i < NUM_BANDS; ++i)
    {
        const float center = centerFreq(i);
        const float bw     = bandwidth(i);
        bands_.emplace_back(center, sampleRate_, bw);
    }
}

// ---------------------------------------------------------------------------
//  ErbPitchShifter::reset
// ---------------------------------------------------------------------------
void ErbPitchShifter::reset()
{
    // Simplest reset: rebuild all bands (clears all filter states).
    init(sampleRate_);
}

// ---------------------------------------------------------------------------
//  ErbPitchShifter::processBlock
// ---------------------------------------------------------------------------
void ErbPitchShifter::processBlock(const float* input,
                                   float*       out_sub2,
                                   float*       out_sub1,
                                   float*       out_fifth,
                                   float*       out_oct1,
                                   float*       out_oct2,
                                   int          n)
{
    for (int i = 0; i < n; ++i)
    {
        float sub2 = 0.0f;
        float sub1 = 0.0f;
        float fth  = 0.0f;
        float oct1 = 0.0f;
        float oct2 = 0.0f;

        for (auto& band : bands_)
        {
            band.update(input[i]);
            sub2 += band.down2();
            sub1 += band.down1();
            fth  += band.fifth();
            oct1 += band.up1();
            oct2 += band.up2();
        }

        out_sub2[i]  = sub2;
        out_sub1[i]  = sub1;
        out_fifth[i] = fth;
        out_oct1[i]  = oct1;
        out_oct2[i]  = oct2;
    }
}
