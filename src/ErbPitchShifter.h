#pragma once

#include <cmath>
#include <complex>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

// ---------------------------------------------------------------------------
//  ERB-PS2  –  ERB-band polyphonic pitch shifter
//
//  Algorithm based on:
//    [1] Complex Band-Pass Filters for Analytic Signal Generation and Their
//        Application – Andrew J. Noga (ADA395963)
//        https://apps.dtic.mil/sti/tr/pdf/ADA395963.pdf
//    [2] Real-Time Polyphonic Octave Doubling for the Guitar – E. Thuillier
//        https://core.ac.uk/download/pdf/80719011.pdf
//    [3] schult/terrarium-poly-octave (MIT License)
//        https://github.com/schult/terrarium-poly-octave
//
//  80 complex band-pass filters spaced on the ERB scale (60–1700 Hz) extract
//  narrow analytic-signal bands.  Each band's complex output z = r·e^(jφ) is
//  phase-scaled to produce the shifted voices:
//
//    +1 oct  (g=2):  real(z^2/r)  = (a²−b²)/r          [no sign tracking]
//    +2 oct  (g=4):  2·up1²/r − r                       [no sign tracking]
//    +5th    (g=3/2) = pure 5th (1.5×):
//                    _down1_sign · (a·c − b·d)
//    −1 oct  (g=1/2): _down1_sign · (a·c + b·d)         [sign-tracked √]
//    −2 oct  (g=1/4): applied by halving down1 again     [sign-tracked √√]
//
//  where c = cos(φ/2), d = sin(φ/2) from the half-angle formula.
//
//  Key property: no FFT, no latency window – algorithmic delay ≈ 0 ms.
// ---------------------------------------------------------------------------

// ---- Fast sqrt helpers (C++17 safe via memcpy) ----
// Based on the Quake III inverse sqrt algorithm.
static inline float erb_fastInvSqrt(float x) noexcept
{
    std::uint32_t i;
    std::memcpy(&i, &x, sizeof(float));
    i = 0x5F1FFFF9u - (i >> 1);
    float y;
    std::memcpy(&y, &i, sizeof(float));
    return y * (0.703952253f * (2.38924456f - x * y * y));
}

static inline float erb_fastSqrt(float x) noexcept
{
    return erb_fastInvSqrt(x) * x;
}

// ---------------------------------------------------------------------------
//  ErbBandShifter
//  One complex BPF band + phase-scaling for all 5 pitched voices.
// ---------------------------------------------------------------------------
class ErbBandShifter
{
public:
    ErbBandShifter() = default;

    // center      : band centre frequency (Hz)
    // sample_rate : processing sample rate (Hz)
    // bw          : ERB approximated bandwidth (Hz, full width)
    ErbBandShifter(float center, float sample_rate, float bw)
    {
        // Prototype is a 2nd-order Butterworth LPF (Audio EQ Cookbook, RBJ),
        // frequency-shifted to become a complex BPF via the transform in [1].
        // All maths in double precision for accurate coefficient calculation.
        constexpr double PI    = 3.14159265358979323846;
        const    auto    j     = std::complex<double>(0.0, 1.0);
        const    double  sqrt2 = std::sqrt(2.0);

        const double w0     = PI * static_cast<double>(bw) / static_cast<double>(sample_rate);
        const double cos_w0 = std::cos(w0);
        const double sin_w0 = std::sin(w0);
        const double a0     = 1.0 + sqrt2 * sin_w0 / 2.0;
        const double g      = (1.0 - cos_w0) / (2.0 * a0);

        const double             w1  = 2.0 * PI * static_cast<double>(center) / static_cast<double>(sample_rate);
        const std::complex<double> e1  = std::exp(j * w1);
        const std::complex<double> e2  = std::exp(j * w1 * 2.0);

        const auto d0c = g;
        const auto d1c = e1 * (2.0 * g);
        const auto d2c = e2 * g;
        const auto c1c = e1 * (-2.0 * cos_w0 / a0);
        const auto c2c = e2 * ((1.0 - sqrt2 * sin_w0 / 2.0) / a0);

        _d0 = static_cast<float>(d0c);
        _d1 = { static_cast<float>(d1c.real()), static_cast<float>(d1c.imag()) };
        _d2 = { static_cast<float>(d2c.real()), static_cast<float>(d2c.imag()) };
        _c1 = { static_cast<float>(c1c.real()), static_cast<float>(c1c.imag()) };
        _c2 = { static_cast<float>(c2c.real()), static_cast<float>(c2c.imag()) };
    }

    // Process one input sample.  All voice outputs are updated.
    void update(float sample)
    {
        // ---- Complex BPF (Direct Form I, complex state) ----
        const float prev_y_imag = _y.imag();
        _y  = _s2 + _d0 * sample;
        _s2 = _s1 + _d1 * sample - _c1 * _y;
        _s1 =       _d2 * sample - _c2 * _y;

        // Branch-cut detection: flip _down1_sign when _y crosses
        // the negative real axis with a sign change in its imaginary part.
        if ((_y.real() < 0.0f) &&
            (std::signbit(_y.imag()) != std::signbit(prev_y_imag)))
        {
            _down1_sign = -_down1_sign;
        }

        const float a    = _y.real();
        const float b    = _y.imag();
        const float r_sq = a * a + b * b;

        if (r_sq < 1e-20f)
        {
            _up1 = _up2 = _fifth = _down2 = 0.0f;
            _down1 = {};
            return;
        }

        const float inv_r = erb_fastInvSqrt(r_sq);
        const float r     = r_sq * inv_r;          // ≈ sqrt(r_sq)

        // ---- +1 oct (g=2):  (a²−b²)/r = r·cos(2φ) ----
        _up1 = (a * a - b * b) * inv_r;

        // ---- +2 oct (g=4):  2·up1²/r − r = r·cos(4φ) ----
        _up2 = 2.0f * _up1 * _up1 * inv_r - r;

        // ---- Half-angle: c = cos(φ/2),  d = sin(φ/2) ----
        const float x      = 0.5f * a * inv_r;                           // cos(φ)/2
        const float c      = erb_fastSqrt(0.5f + x);                     // cos(φ/2)
        const float b_sign = (b < 0.0f) ? -1.0f : 1.0f;
        const float d      = b_sign * erb_fastSqrt(std::max(0.0f, 0.5f - x));  // sin(φ/2)

        // ---- +5th (g=3/2):  _down1_sign · (a·c − b·d) = _down1_sign · r·cos(3φ/2) ----
        // Uses pure-fifth ratio 3/2 ≈ 1.4983 = equal-temperament fifth (< 2 cents error).
        _fifth = _down1_sign * (a * c - b * d);

        // ---- −1 oct (g=1/2):  _down1_sign · (a·c + b·d) = _down1_sign · r·cos(φ/2) ----
        const auto prev_down1 = _down1;
        _down1 = _down1_sign *
                 std::complex<float>(a * c + b * d,
                                     b * c - a * d);

        // Update _down2_sign based on continuity of _down1.
        if ((_down1.real() < 0.0f) &&
            (std::signbit(_down1.imag()) != std::signbit(prev_down1.imag())))
        {
            _down2_sign = -_down2_sign;
        }

        // ---- −2 oct (g=1/4):  half-angle applied to _down1 ----
        {
            const float da    = _down1.real();
            const float db    = _down1.imag();
            const float dr_sq = da * da + db * db;
            if (dr_sq < 1e-20f)
            {
                _down2 = 0.0f;
            }
            else
            {
                const float dinv_r = erb_fastInvSqrt(dr_sq);
                const float dx     = 0.5f * da * dinv_r;
                const float dc     = erb_fastSqrt(0.5f + dx);
                const float dbs    = (db < 0.0f) ? -1.0f : 1.0f;
                const float dd     = dbs * erb_fastSqrt(std::max(0.0f, 0.5f - dx));
                _down2 = _down2_sign * (da * dc + db * dd);
            }
        }
    }

    float up2()   const { return _up2;          }
    float up1()   const { return _up1;          }
    float fifth() const { return _fifth;        }
    float down1() const { return _down1.real(); }
    float down2() const { return _down2;        }

private:
    // Complex BPF coefficients
    float               _d0 = 0.0f;
    std::complex<float> _d1{};
    std::complex<float> _d2{};
    std::complex<float> _c1{};
    std::complex<float> _c2{};

    // Filter state
    std::complex<float> _s1{};
    std::complex<float> _s2{};
    std::complex<float> _y{};

    // Voice outputs
    float               _up1   = 0.0f;
    float               _up2   = 0.0f;
    float               _fifth = 0.0f;
    std::complex<float> _down1{};
    float               _down2 = 0.0f;

    // Branch-cut sign trackers
    float _down1_sign = 1.0f;
    float _down2_sign = 1.0f;
};

// ---------------------------------------------------------------------------
//  ErbPitchShifter
//  Bank of NUM_BANDS ErbBandShifters spaced on the ERB scale (60–1700 Hz).
//  Processes at whatever sample rate is passed to init() – no decimation.
// ---------------------------------------------------------------------------
class ErbPitchShifter
{
public:
    static constexpr int NUM_BANDS = 80;

    // Must be called once before processBlock().
    void init(float sampleRate);

    // Reset all internal state (equivalent to re-calling init).
    void reset();

    // Process n input samples, filling one output buffer per pitched voice.
    // Each output buffer must have at least n elements.
    void processBlock(const float* input,
                      float*       out_sub2,
                      float*       out_sub1,
                      float*       out_fifth,
                      float*       out_oct1,
                      float*       out_oct2,
                      int          n);

private:
    // ERB-scale centre frequency formula:  f(n) = 480·2^(0.027n) − 420  [Hz]
    static float centerFreq(int n)
    {
        return 480.0f * std::pow(2.0f, 0.027f * static_cast<float>(n)) - 420.0f;
    }

    // Harmonic-mean bandwidth between adjacent band centres.
    static float bandwidth(int n)
    {
        const float f0 = centerFreq(n - 1);
        const float f1 = centerFreq(n);
        const float f2 = centerFreq(n + 1);
        const float a  = f2 - f1;
        const float b  = f1 - f0;
        const float ab = a + b;
        return (ab > 0.0f) ? 2.0f * a * b / ab : 1.0f;
    }

    float                       sampleRate_ = 48000.0f;
    std::vector<ErbBandShifter> bands_;
};
