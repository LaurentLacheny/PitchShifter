#pragma once
// ============================================================
//  ErbOctaver.h  –  ERB-PS2 polyphonic pitch shifter
//  Ported from src/ErbPitchShifter.cpp (PC version)
//  Adapted for Teensy / Arduino (no std::vector, static alloc)
//
//  Algorithm references:
//    Noga ADA395963, Thuillier 2016, schult/terrarium-poly-octave (MIT)
//
//  Usage: inherit from AudioStream (1 input, 1 output)
//         call setParams() to update mix levels
// ============================================================
#include <Arduino.h>
#include <AudioStream.h>
#include <arm_math.h>      // CMSIS-DSP (comes with Teensyduino)
#include "TeensyParams.h"

// ---- ERB scale parameters ----
static constexpr int   ERB_BANDS   = 80;
static constexpr float ERB_ALPHA   = 0.027f;
static constexpr float ERB_F0      = 480.0f;
static constexpr float ERB_OFFSET  = 420.0f;

// ---- Fast inverse sqrt (C++17, no UB) ----
static inline float erb_fastInvSqrt(float x) {
    uint32_t bits;
    memcpy(&bits, &x, 4);
    bits = 0x5f375a86u - (bits >> 1);
    float y;
    memcpy(&y, &bits, 4);
    y = y * (1.5f - 0.5f * x * y * y);
    return y;
}

// ============================================================
//  Per-band complex BPF + phase-scaling logic
// ============================================================
class ErbBandShifter {
public:
    void init(float fc, float sampleRate)
    {
        // 2nd-order complex BPF via bilinear transform
        float w0 = 2.0f * (float)M_PI * fc / sampleRate;
        // ERB bandwidth
        float bw = 24.7f * (4.37f * fc / 1000.0f + 1.0f);
        float Q  = fc / bw;
        float alpha = arm_sin_f32(w0) / (2.0f * Q);
        float cosw0 = arm_cos_f32(w0);

        // 2nd-order BP (Audio-EQ-Cookbook): peak gain = 1
        float b0 = alpha;
        float b2 = -alpha;
        float a0 =  1.0f + alpha;
        float a1 = -2.0f * cosw0;
        float a2 =  1.0f - alpha;

        b0_ = b0 / a0;
        b2_ = b2 / a0;
        a1_ = a1 / a0;
        a2_ = a2 / a0;

        // 90°-shifted BPF – approximate via all-pass phase shift
        // We implement a quadrature pair by using the same filter
        // with a 1-sample delay (Hilbert approximation)
        xQ1_ = xQ2_ = yQ1_ = yQ2_ = 0.0f;
        xI1_ = xI2_ = yI1_ = yI2_ = 0.0f;
    }

    // Process one sample → returns real part of analytic signal + quadrature
    // sub2=(-2oct), sub1=(-1oct), fifth=(+5th), oct1=(+1oct), oct2=(+2oct)
    void process(float in,
                 float& sub2, float& sub1,
                 float& fifth, float& oct1, float& oct2)
    {
        // In-phase BPF
        float a = b0_ * in + b2_ * xI2_ - a1_ * yI1_ - a2_ * yI2_;
        xI2_ = xI1_; xI1_ = in;
        yI2_ = yI1_; yI1_ = a;

        // Quadrature BPF (delayed input approximation)
        float qin = xI1_;  // 1-sample delay of input → ~90° phase shift at fc
        float b = b0_ * qin + b2_ * xQ2_ - a1_ * yQ1_ - a2_ * yQ2_;
        xQ2_ = xQ1_; xQ1_ = qin;
        yQ2_ = yQ1_; yQ1_ = b;

        // r = |z| approximation
        float r2 = a * a + b * b;
        float invR = (r2 > 1e-18f) ? erb_fastInvSqrt(r2) : 0.0f;
        float r    = r2 * invR;

        // ---- +1 oct: z² / r ----
        float up1 = (a * a - b * b) * invR;

        // ---- +2 oct: (2·up1² / r) - r ----
        float up2 = (2.0f * up1 * up1 * invR) - r;

        // ---- +5th: Re{ sqrt(r) · e^(j·φ/2) } ----
        // half-angle: cos(φ/2)= sqrt((1+cos)/2), sin(φ/2)= sqrt((1-cos)/2)
        float cosP  = (r > 1e-9f) ? a / r : 0.0f;
        float sinP  = (r > 1e-9f) ? b / r : 0.0f;
        float h1c = sqrtf(0.5f * (1.0f + cosP));
        float h1s = (sinP >= 0.0f ? 1.0f : -1.0f) * sqrtf(0.5f * (1.0f - cosP));
        float sqrtR = sqrtf(r);
        fifth = sqrtR * h1c;   // Re{ sqrt(r) · e^(jφ/2) }

        // ---- -1 oct: same half-angle on input ----
        sub1 = a * h1c + b * h1s;  // real part of z · e^(-jφ/2) approx

        // ---- -2 oct: half-angle on down1 ----
        float d1c = (r > 1e-9f) ? sub1 / r : 0.0f;
        float oneMinD = 1.0f - d1c;
        float d2c = sqrtf(0.5f * (1.0f + d1c));
        float d2s = (sinP >= 0.0f ? 1.0f : -1.0f) * sqrtf((oneMinD > 0.0f) ? 0.5f * oneMinD : 0.0f);
        sub2 = sub1 * d2c + sqrtR * d2s;

        oct1 = up1;
        oct2 = up2;
    }

private:
    float b0_, b2_, a1_, a2_;
    float xI1_, xI2_, yI1_, yI2_;   // in-phase filter state
    float xQ1_, xQ2_, yQ1_, yQ2_;   // quadrature filter state
};

// ============================================================
//  ErbOctaver : AudioStream (1 in, 1 out)
// ============================================================
class ErbOctaver : public AudioStream {
public:
    ErbOctaver() : AudioStream(1, inputQueueArray_) {}

    void begin(float sampleRate = AUDIO_SAMPLE_RATE_EXACT)
    {
        sampleRate_ = sampleRate;
        for (int n = 0; n < ERB_BANDS; n++) {
            float fc = ERB_F0 * powf(2.0f, ERB_ALPHA * n) - ERB_OFFSET;
            if (fc < 20.0f)   fc = 20.0f;
            if (fc > 20000.0f) fc = 20000.0f;
            bands_[n].init(fc, sampleRate_);
        }
        memset(&params_, 0, sizeof(params_));
        params_.voiceLevel[VOICE_DRY] = 0.8f;
        swellLevel_    = 0.0f;
        swellRiseRate_ = 1.0f / (params_.attackTime * sampleRate_);
    }

    void setParams(const TeensyParams& p)
    {
        params_ = p;
        swellRiseRate_ = (p.attackTime > 0.0001f)
                         ? 1.0f / (p.attackTime * sampleRate_)
                         : 1000.0f;
    }

    // Teensy Audio Library callback – called every 128 samples
    void update() override
    {
        audio_block_t* in = receiveReadOnly(0);
        if (!in) return;

        audio_block_t* out = allocate();
        if (!out) { release(in); return; }

        const float SCALE = 1.0f / 32767.0f;
        const float UNSCALE = 32767.0f;

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float x = in->data[i] * SCALE;

            // --- Swell gate ---
            float xAbs = fabsf(x);
            if (xAbs < 0.001f) {          // ~-60 dBFS threshold
                swellLevel_ = 0.0f;
            } else {
                swellLevel_ += swellRiseRate_ / sampleRate_;
                if (swellLevel_ > 1.0f) swellLevel_ = 1.0f;
            }

            // --- ERB band accumulation ---
            float mixSub2 = 0.0f, mixSub1 = 0.0f;
            float mixFifth= 0.0f, mixOct1 = 0.0f, mixOct2 = 0.0f;

            for (int n = 0; n < ERB_BANDS; n++) {
                float s2, s1, f5, o1, o2;
                bands_[n].process(x, s2, s1, f5, o1, o2);
                mixSub2 += s2;
                mixSub1 += s1;
                mixFifth+= f5;
                mixOct1 += o1;
                mixOct2 += o2;
            }

            // Band normalisation (empirical)
            const float NORM = 1.0f / (float)ERB_BANDS;
            mixSub2 *= NORM; mixSub1 *= NORM;
            mixFifth*= NORM; mixOct1 *= NORM; mixOct2 *= NORM;

            // --- Mix with swell on pitched voices ---
            float sw = swellLevel_;
            float y = x             * params_.voiceLevel[VOICE_DRY]
                    + mixSub2 * sw  * params_.voiceLevel[VOICE_SUB2]
                    + mixSub1 * sw  * params_.voiceLevel[VOICE_SUB1]
                    + mixFifth* sw  * params_.voiceLevel[VOICE_FIFTH]
                    + mixOct1 * sw  * params_.voiceLevel[VOICE_OCT1]
                    + mixOct2 * sw  * params_.voiceLevel[VOICE_OCT2];

            y *= params_.masterVolume;

            // Soft clip
            if      (y >  1.0f) y =  1.0f;
            else if (y < -1.0f) y = -1.0f;

            out->data[i] = (int16_t)(y * UNSCALE);
        }

        release(in);
        transmit(out);
        release(out);
    }

private:
    audio_block_t*  inputQueueArray_[1];
    ErbBandShifter  bands_[ERB_BANDS];
    TeensyParams    params_;
    float           sampleRate_    = AUDIO_SAMPLE_RATE_EXACT;
    float           swellLevel_    = 0.0f;
    float           swellRiseRate_ = 200.0f;
};
