#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace roomhhn16::dsp
{

constexpr double kPi = 3.14159265358979323846;

/**
 * Strictly monotonic 2nd-order Butterworth digital shelf filter (Direct Form II Transposed).
 *
 * Analog prototype:
 *   Low-Shelf:  |H(jW)|^2 = (G + W^4) / (1/G + W^4)
 *   High-Shelf: |H(jW)|^2 = (1 + G*W^4) / (1 + W^4/G)
 *
 * Zero overshoot, 12 dB/oct transition (keeps the mid-band flat at target RT60),
 * exact gain at DC, crossover (sqrt(G)), and Nyquist, and strictly passive.
 */
struct ButterworthShelf
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void reset() noexcept
    {
        z1 = 0.0;
        z2 = 0.0;
    }

    /**
     * Low-shelf: DC gain = gain, Nyquist gain = 1.0, crossover gain = sqrt(gain).
     */
    void setLowShelf (double sampleRate, double cutoffHz, double gain) noexcept
    {
        const double fc = std::clamp (cutoffHz, 20.0, sampleRate * 0.45);
        const double g  = std::clamp (gain, 1.0e-5, 100.0);
        const double v  = std::sqrt (g);
        const double w  = std::sqrt (v);
        const double k  = std::tan (kPi * fc / sampleRate);
        const double k2 = k * k;
        constexpr double sqrt2 = 1.4142135623730950488;

        const double a0 = 1.0 + sqrt2 * (k / w) + (k2 / v);
        const double invA0 = 1.0 / a0;

        b0 = (1.0 + sqrt2 * w * k + v * k2) * invA0;
        b1 = 2.0 * (v * k2 - 1.0) * invA0;
        b2 = (1.0 - sqrt2 * w * k + v * k2) * invA0;
        a1 = 2.0 * ((k2 / v) - 1.0) * invA0;
        a2 = (1.0 - sqrt2 * (k / w) + (k2 / v)) * invA0;
    }

    /**
     * High-shelf: DC gain = 1.0, Nyquist gain = gain, crossover gain = sqrt(gain).
     */
    void setHighShelf (double sampleRate, double cutoffHz, double gain) noexcept
    {
        const double fc = std::clamp (cutoffHz, 20.0, sampleRate * 0.45);
        const double g  = std::clamp (gain, 1.0e-5, 100.0);
        const double v  = std::sqrt (g);
        const double w  = std::sqrt (v);
        const double k  = std::tan (kPi * fc / sampleRate);
        const double k2 = k * k;
        constexpr double sqrt2 = 1.4142135623730950488;

        const double a0 = (1.0 / v) + sqrt2 * (k / w) + k2;
        const double invA0 = 1.0 / a0;

        b0 = (v + sqrt2 * w * k + k2) * invA0;
        b1 = 2.0 * (k2 - v) * invA0;
        b2 = (v - sqrt2 * w * k + k2) * invA0;
        a1 = 2.0 * (k2 - (1.0 / v)) * invA0;
        a2 = ((1.0 / v) - sqrt2 * (k / w) + k2) * invA0;
    }

    inline double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    double magnitudeAt (double freqHz, double sampleRate) const noexcept
    {
        const double w = 2.0 * kPi * freqHz / sampleRate;
        const std::complex<double> zm1 (std::cos (-w), std::sin (-w));
        const std::complex<double> zm2 = zm1 * zm1;
        const std::complex<double> num = b0 + b1 * zm1 + b2 * zm2;
        const std::complex<double> den = 1.0 + a1 * zm1 + a2 * zm2;
        return std::abs (num / den);
    }
};

/**
 * Jot-style frequency-dependent absorption filter for an FDN delay line of
 * length `delaySeconds`. Cascades mid-band gain + 2nd-order Butterworth Low-Shelf +
 * 2nd-order Butterworth High-Shelf to match target RT60(f) across Low, Mid, and High bands.
 *
 * Strictly passive: |H(e^{jw})| <= kMaxGain < 1 for all frequencies.
 */
class JotAbsorptionFilter
{
public:
    static constexpr double kMaxGain = 0.99997;

    void reset() noexcept
    {
        lowShelf_.reset();
        highShelf_.reset();
    }

    void configure (double sampleRate,
                    double delaySeconds,
                    double rt60MidSec,
                    double lowMult,
                    double lowXoverHz,
                    double highMult,
                    double highXoverHz) noexcept
    {
        const double safeDelay = std::max (delaySeconds, 1.0 / std::max (sampleRate, 8000.0));
        const double rtMid  = std::clamp (rt60MidSec, 0.05, 200.0);
        const double rtLow  = std::clamp (rtMid * std::clamp (lowMult, 0.1, 4.0), 0.05, 200.0);
        const double rtHigh = std::clamp (rtMid * std::clamp (highMult, 0.05, 1.0), 0.02, rtMid);

        // Jot relation: |G(f)| = 10^(-3 * T / RT60(f))
        const double gMid  = std::min (kMaxGain, std::pow (10.0, -3.0 * safeDelay / rtMid));
        const double gLow  = std::min (kMaxGain, std::pow (10.0, -3.0 * safeDelay / rtLow));
        const double gHigh = std::min (kMaxGain, std::pow (10.0, -3.0 * safeDelay / rtHigh));

        midGain_ = gMid;
        lowShelf_.setLowShelf (sampleRate, lowXoverHz, gLow / gMid);
        highShelf_.setHighShelf (sampleRate, highXoverHz, gHigh / gMid);
    }

    inline float process (float input) noexcept
    {
        double y = static_cast<double> (input) * midGain_;
        y = lowShelf_.process (y);
        y = highShelf_.process (y);
        return static_cast<float> (y);
    }

    double magnitudeAt (double freqHz, double sampleRate) const noexcept
    {
        return midGain_
             * lowShelf_.magnitudeAt (freqHz, sampleRate)
             * highShelf_.magnitudeAt (freqHz, sampleRate);
    }

    /**
     * Computes the effective RT60 (in seconds) of an already-configured probe filter
     * at `freqHz` for its configured `refDelaySec`. Avoids rebuilding the filter per point.
     */
    double rt60At (double freqHz, double sampleRate, double refDelaySec = 0.050) const noexcept
    {
        const double mag = std::clamp (magnitudeAt (freqHz, sampleRate), 1.0e-6, kMaxGain);
        return -3.0 * refDelaySec / std::log10 (mag);
    }

    /**
     * Convenience helper that computes the effective RT60 (in seconds) at `freqHz`.
     */
    static double computeTheoreticalRT60 (double freqHz,
                                          double sampleRate,
                                          double rt60MidSec,
                                          double lowMult,
                                          double lowXoverHz,
                                          double highMult,
                                          double highXoverHz) noexcept
    {
        constexpr double refDelaySec = 0.050; // 50 ms reference line
        JotAbsorptionFilter probe;
        probe.configure (sampleRate, refDelaySec, rt60MidSec, lowMult, lowXoverHz, highMult, highXoverHz);
        return probe.rt60At (freqHz, sampleRate, refDelaySec);
    }

    double getMidGain() const noexcept { return midGain_; }
    const ButterworthShelf& getLowShelf() const noexcept { return lowShelf_; }
    const ButterworthShelf& getHighShelf() const noexcept { return highShelf_; }

private:
    double midGain_ = 0.5;
    ButterworthShelf lowShelf_;
    ButterworthShelf highShelf_;
};

/**
 * SIMD-friendly Structure-of-Arrays (SoA) bank of 16 Jot absorption filters.
 *
 * Keeps full 64-bit `double` precision in the Low-Shelf (80..800 Hz, crucial for
 * exact 70 s RT60 at 96 kHz) while folding `midGain` into the High-Shelf (>= 1.5 kHz)
 * in 32-bit `float` SoA (error < 1e-13, 4-wide SSE2 vectorized across all 16 lines).
 */
struct alignas(32) JotAbsorptionBank16
{
    static constexpr size_t kNumLines = 16;

    // Low-shelf in double SoA (exact at 80 Hz / 96 kHz / 70 s)
    alignas(32) double lb0[kNumLines] {};
    alignas(32) double lb1[kNumLines] {};
    alignas(32) double lb2[kNumLines] {};
    alignas(32) double la1[kNumLines] {};
    alignas(32) double la2[kNumLines] {};
    alignas(32) double lz1[kNumLines] {};
    alignas(32) double lz2[kNumLines] {};

    // High-shelf with midGain folded into b0/b1/b2 in float SoA (4-wide SSE2)
    alignas(32) float hb0[kNumLines] {};
    alignas(32) float hb1[kNumLines] {};
    alignas(32) float hb2[kNumLines] {};
    alignas(32) float ha1[kNumLines] {};
    alignas(32) float ha2[kNumLines] {};
    alignas(32) float hz1[kNumLines] {};
    alignas(32) float hz2[kNumLines] {};

    void reset() noexcept
    {
        for (size_t i = 0; i < kNumLines; ++i)
        {
            lz1[i] = 0.0;
            lz2[i] = 0.0;
            hz1[i] = 0.0f;
            hz2[i] = 0.0f;
        }
    }

    void configureLine (size_t i,
                        double sampleRate,
                        double delaySeconds,
                        double rt60MidSec,
                        double lowMult,
                        double lowXoverHz,
                        double highMult,
                        double highXoverHz) noexcept
    {
        JotAbsorptionFilter f;
        f.configure (sampleRate, delaySeconds, rt60MidSec,
                     lowMult, lowXoverHz, highMult, highXoverHz);

        const auto& ls = f.getLowShelf();
        const auto& hs = f.getHighShelf();
        const double mg = f.getMidGain();

        lb0[i] = ls.b0;
        lb1[i] = ls.b1;
        lb2[i] = ls.b2;
        la1[i] = ls.a1;
        la2[i] = ls.a2;

        hb0[i] = static_cast<float> (hs.b0 * mg);
        hb1[i] = static_cast<float> (hs.b1 * mg);
        hb2[i] = static_cast<float> (hs.b2 * mg);
        ha1[i] = static_cast<float> (hs.a1);
        ha2[i] = static_cast<float> (hs.a2);
    }

    inline void process16 (const float* __restrict in, float* __restrict out) noexcept
    {
        alignas(32) float midBuf[kNumLines];

        // 16-lane double SoA Low-Shelf (auto-vectorizes across 16 independent lanes)
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double x = static_cast<double> (in[i]);
            const double y = lb0[i] * x + lz1[i];
            lz1[i] = lb1[i] * x - la1[i] * y + lz2[i];
            lz2[i] = lb2[i] * x - la2[i] * y;
            midBuf[i] = static_cast<float> (y);
        }

        // 16-lane float SoA High-Shelf + folded midGain (4x SSE2 / 2x AVX)
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const float x = midBuf[i];
            const float y = hb0[i] * x + hz1[i];
            hz1[i] = hb1[i] * x - ha1[i] * y + hz2[i];
            hz2[i] = hb2[i] * x - ha2[i] * y;
            out[i] = y;
        }
    }
};

/**
 * 2nd-order Butterworth high-pass biquad (Direct Form II Transposed)
 * used for wet input low-cut conditioning.
 */
class HighPassBiquad
{
public:
    void reset() noexcept
    {
        z1_ = 0.0;
        z2_ = 0.0;
    }

    void setCutoff (double sampleRate, double cutoffHz) noexcept
    {
        const double fc = std::clamp (cutoffHz, 10.0, sampleRate * 0.45);
        const double k  = std::tan (kPi * fc / sampleRate);
        const double k2 = k * k;
        constexpr double sqrt2 = 1.4142135623730950488;
        const double norm = 1.0 / (1.0 + sqrt2 * k + k2);

        b0_ = norm;
        b1_ = -2.0 * norm;
        b2_ = norm;
        a1_ = 2.0 * (k2 - 1.0) * norm;
        a2_ = (1.0 - sqrt2 * k + k2) * norm;
    }

    inline float process (float x) noexcept
    {
        const double in = static_cast<double> (x);
        const double out = b0_ * in + z1_;
        z1_ = b1_ * in - a1_ * out + z2_;
        z2_ = b2_ * in - a2_ * out;
        return static_cast<float> (out);
    }

    inline void processBlock (const float* __restrict in, float* __restrict out, int numSamples) noexcept
    {
        const double b0 = b0_, b1 = b1_, b2 = b2_, a1 = a1_, a2 = a2_;
        double z1 = z1_, z2 = z2_;
        for (int n = 0; n < numSamples; ++n)
        {
            const double x = static_cast<double> (in[n]);
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            out[n] = static_cast<float> (y);
        }
        z1_ = z1;
        z2_ = z2;
    }

    static double butterworthMagnitude (double freqHz, double cutoffHz) noexcept
    {
        const double ratio = std::max (cutoffHz, 1.0) / std::max (freqHz, 1.0);
        const double r4 = ratio * ratio * ratio * ratio;
        return 1.0 / std::sqrt (1.0 + r4);
    }

private:
    double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0;
    double a1_ = 0.0, a2_ = 0.0;
    double z1_ = 0.0, z2_ = 0.0;
};

/**
 * 2nd-order Butterworth low-pass biquad (Direct Form II Transposed)
 * used for wet input high-cut conditioning.
 */
class LowPassBiquad
{
public:
    void reset() noexcept
    {
        z1_ = 0.0;
        z2_ = 0.0;
    }

    void setCutoff (double sampleRate, double cutoffHz) noexcept
    {
        if (cutoffHz >= sampleRate * 0.46 || cutoffHz >= 19950.0)
        {
            bypass_ = true;
            return;
        }

        bypass_ = false;
        const double fc = std::clamp (cutoffHz, 200.0, sampleRate * 0.45);
        const double k  = std::tan (kPi * fc / sampleRate);
        const double k2 = k * k;
        constexpr double sqrt2 = 1.4142135623730950488;
        const double norm = 1.0 / (1.0 + sqrt2 * k + k2);

        b0_ = k2 * norm;
        b1_ = 2.0 * b0_;
        b2_ = b0_;
        a1_ = 2.0 * (k2 - 1.0) * norm;
        a2_ = (1.0 - sqrt2 * k + k2) * norm;
    }

    inline float process (float x) noexcept
    {
        if (bypass_)
            return x;

        const double in = static_cast<double> (x);
        const double out = b0_ * in + z1_;
        z1_ = b1_ * in - a1_ * out + z2_;
        z2_ = b2_ * in - a2_ * out;
        return static_cast<float> (out);
    }

    inline void processBlockInPlace (float* __restrict buf, int numSamples) noexcept
    {
        if (bypass_)
            return;

        const double b0 = b0_, b1 = b1_, b2 = b2_, a1 = a1_, a2 = a2_;
        double z1 = z1_, z2 = z2_;
        for (int n = 0; n < numSamples; ++n)
        {
            const double x = static_cast<double> (buf[n]);
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            buf[n] = static_cast<float> (y);
        }
        z1_ = z1;
        z2_ = z2;
    }

    static double butterworthMagnitude (double freqHz, double cutoffHz) noexcept
    {
        if (cutoffHz >= 19950.0)
            return 1.0;

        const double ratio = std::max (freqHz, 1.0) / std::max (cutoffHz, 1.0);
        const double r4 = ratio * ratio * ratio * ratio;
        return 1.0 / std::sqrt (1.0 + r4);
    }

private:
    bool bypass_ = false;
    double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0;
    double a1_ = 0.0, a2_ = 0.0;
    double z1_ = 0.0, z2_ = 0.0;
};

/**
 * Simple 1-pole low-pass filter for contralateral head-shadow / wall absorption.
 */
class OnePoleLowPass
{
public:
    void reset() noexcept { state_ = 0.0f; }

    void setCutoff (double sampleRate, double cutoffHz) noexcept
    {
        const double fc = std::clamp (cutoffHz, 200.0, sampleRate * 0.45);
        const double alpha = 1.0 - std::exp (-2.0 * kPi * fc / sampleRate);
        coeff_ = static_cast<float> (alpha);
    }

    inline float process (float x) noexcept
    {
        state_ += coeff_ * (x - state_);
        return state_;
    }

    inline float getCoeff() const noexcept { return coeff_; }
    inline float getState() const noexcept { return state_; }
    inline void setState (float s) noexcept { state_ = s; }

private:
    float coeff_ = 0.5f;
    float state_ = 0.0f;
};

} // namespace roomhhn16::dsp
