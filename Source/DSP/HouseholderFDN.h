#pragma once

#include "AbsorptionFilter.h"
#include "DelayLine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace roomhhn16::dsp
{

/**
 * True-Stereo N=16 Permuted Householder Feedback Delay Network (FDN).
 *
 * Feedback Matrix:
 *   A(theta) = G(theta) * P_LR * H_16
 *
 * where:
 *   - H_16 = I_16 - (2/16) * 1 * 1^T is the exact O(N) N=16 Householder reflection.
 *   - P_LR cyclically shifts channels 0..7 and 8..15 independently so the 0.875
 *     diagonal never reflects back onto the same delay line.
 *   - G(theta) applies alternating orthogonal 2x2 Givens rotations R(+/-theta)
 *     between L/R pairs (i, i+8) for symmetric, controllable True-Stereo cross-feed.
 *
 * Because H_16, P_LR, and G(theta) are each strictly orthogonal, A(theta) is
 * strictly lossless: A(theta)^T * A(theta) = I_16 for all theta.
 *
 * Performance architecture:
 *   Because the shortest delay line exceeds ~200 samples even at minimum Size,
 *   `processBlock` decouples each sub-block (<= 64 samples) into:
 *     1) SIMD-vectorized Hermite delay readout (contiguous linear spans when the
 *        slow <= 2 Hz LFO stays within an integer sample interval),
 *     2) 16-lane SoA SIMD Jot absorption filters (double Low-Shelf + float High-Shelf),
 *     3) Trig-free cached Givens + Householder feedback matrix & stereo readout,
 *     4) Bulk contiguous delay line writes.
 */
class HouseholderFDN
{
public:
    static constexpr size_t kNumLines = 16;
    static constexpr size_t kHalfLines = 8;
    static constexpr int kMaxSubBlock = 64;

    void prepare (double sampleRate, float maxSizeScale = 2.6f)
    {
        sampleRate_ = sampleRate;
        maxSizeScale_ = maxSizeScale;
        modExcursionScale_ = static_cast<float> (0.0014 * sampleRate_);

        // 16 logarithmically spaced nominal delay times (~23.7 ms to ~92.1 ms)
        // assigned to L (0..7) and R (8..15) via Thue-Morse interleaving so both
        // hemispheres have identical mean delay (~53.8 ms) with zero shared lengths.
        static constexpr std::array<double, kNumLines> kSortedMs = {
            23.7, 25.9, 28.3, 31.1,
            34.1, 37.3, 40.9, 44.7,
            48.9, 53.6, 58.7, 64.3,
            70.4, 77.1, 84.3, 92.1
        };
        static constexpr std::array<size_t, kHalfLines> kIdxL = { 0, 3, 5, 6, 8, 11, 13, 14 };
        static constexpr std::array<size_t, kHalfLines> kIdxR = { 1, 2, 4, 7, 9, 10, 12, 15 };

        std::vector<int> usedPrimes;
        usedPrimes.reserve (kNumLines);

        const float maxModSamples = static_cast<float> (std::ceil (0.0022 * sampleRate)); // ~2.2 ms headroom

        minBaseDelaySamples_ = 1.0e9f;
        for (size_t k = 0; k < kHalfLines; ++k)
        {
            const int targetL = static_cast<int> (std::round (kSortedMs[kIdxL[k]] * 0.001 * sampleRate));
            const int primeL  = nearestUniquePrime (targetL, usedPrimes);
            usedPrimes.push_back (primeL);
            baseDelaySamples_[k] = static_cast<float> (primeL);
            minBaseDelaySamples_ = std::min (minBaseDelaySamples_, baseDelaySamples_[k]);

            const int targetR = static_cast<int> (std::round (kSortedMs[kIdxR[k]] * 0.001 * sampleRate));
            const int primeR  = nearestUniquePrime (targetR, usedPrimes);
            usedPrimes.push_back (primeR);
            baseDelaySamples_[kHalfLines + k] = static_cast<float> (primeR);
            minBaseDelaySamples_ = std::min (minBaseDelaySamples_, baseDelaySamples_[kHalfLines + k]);
        }

        for (size_t i = 0; i < kNumLines; ++i)
        {
            const auto maxSamples = static_cast<size_t> (
                std::ceil (baseDelaySamples_[i] * maxSizeScale_ + maxModSamples)) + 16;
            delays_[i].prepare (maxSamples);
        }

        // Incommensurate LFO rate multipliers across all 16 lines
        static constexpr std::array<double, kNumLines> kLfoRateRatios = {
            0.67, 0.73, 0.79, 0.86, 0.94, 1.03, 1.13, 1.24,
            0.70, 0.76, 0.83, 0.90, 0.98, 1.08, 1.18, 1.31
        };
        lfoRateRatios_ = kLfoRateRatios;

        // Distributed initial phases around the unit circle
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double phase = (2.0 * kPi * static_cast<double> (i)) / static_cast<double> (kNumLines)
                               + 0.37 * static_cast<double> (i % 5);
            lfoCos_[i] = std::cos (phase);
            lfoSin_[i] = std::sin (phase);
        }

        cachedCrossfeed_ = -1.0f;
        updateGivensCache (0.35f);

        updateModRate (0.35);
        updateAbsorption (1.0, 1.8, 1.15, 250.0, 0.45, 4500.0);
        reset();
    }

    void reset() noexcept
    {
        for (size_t i = 0; i < kNumLines; ++i)
            delays_[i].reset();
        absorptionBank_.reset();
    }

    /**
     * Recomputes per-line Jot absorption filters for the current scaled delay lengths.
     */
    void updateAbsorption (double sizeScale,
                           double rt60MidSec,
                           double lowMult,
                           double lowXoverHz,
                           double highMult,
                           double highXoverHz) noexcept
    {
        const double clampedSize = std::clamp (sizeScale, 0.3, static_cast<double> (maxSizeScale_));
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double delaySec = (static_cast<double> (baseDelaySamples_[i]) * clampedSize) / sampleRate_;
            absorptionBank_.configureLine (i, sampleRate_, delaySec, rt60MidSec,
                                           lowMult, lowXoverHz, highMult, highXoverHz);
        }
    }

    /**
     * Updates LFO phase increments for quadrature oscillators (both 1-sample and 64-sample steps).
     */
    void updateModRate (double modRateHz) noexcept
    {
        const double rate = std::clamp (modRateHz, 0.01, 5.0);
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double w = 2.0 * kPi * (rate * lfoRateRatios_[i]) / sampleRate_;
            lfoOmega_[i] = w;
            lfoIncCos_[i] = std::cos (w);
            lfoIncSin_[i] = std::sin (w);
            const double w64 = w * static_cast<double> (kMaxSubBlock);
            lfoBlock64Cos_[i] = std::cos (w64);
            lfoBlock64Sin_[i] = std::sin (w64);
        }
    }

    /**
     * Renormalizes quadrature LFO states (call once per audio block to eliminate drift).
     */
    void renormalizeLFOs() noexcept
    {
        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double invNorm = 1.0 / std::sqrt (lfoCos_[i] * lfoCos_[i] + lfoSin_[i] * lfoSin_[i]);
            lfoCos_[i] *= invNorm;
            lfoSin_[i] *= invNorm;
        }
    }

    /**
     * Applies the exact orthogonal N=16 matrix A(theta) = G(theta) * P_LR * H_16
     * using precomputed cos/sin values (trig-free inner loop).
     */
    static inline void applyFeedbackMatrixPrecomputed (const float* __restrict in,
                                                       float* __restrict out,
                                                       float c,
                                                       float s) noexcept
    {
        // Step 1: N=16 Householder reflection H_16 = I - (2/16) * 1 * 1^T
        float sum = 0.0f;
        for (size_t i = 0; i < kNumLines; ++i)
            sum += in[i];

        const float scaledSum = 0.125f * sum; // 2 / 16 = 0.125
        alignas(32) float h[kNumLines];
        for (size_t i = 0; i < kNumLines; ++i)
            h[i] = in[i] - scaledSum;

        // Step 2 & 3 fused: Hemisphere cyclic permutation P_LR + Alternating Givens R(+/-theta)
        for (size_t i = 0; i < kHalfLines; ++i)
        {
            const size_t pIdx = (i + 1) & 7;
            const float xL = h[pIdx];
            const float xR = h[kHalfLines + pIdx];
            const float signedS = ((i & 1) == 0) ? s : -s;

            out[i]              = c * xL - signedS * xR;
            out[kHalfLines + i] = signedS * xL + c * xR;
        }
    }

    /**
     * Applies the exact orthogonal N=16 matrix A(theta) = G(theta) * P_LR * H_16.
     * Exposed statically so the verification suite can verify ||A^T A - I|| directly.
     */
    static inline void applyFeedbackMatrix (const std::array<float, kNumLines>& in,
                                            std::array<float, kNumLines>& out,
                                            float crossfeedNorm) noexcept
    {
        const float theta = std::clamp (crossfeedNorm, 0.0f, 1.0f) * static_cast<float> (0.25 * kPi);
        applyFeedbackMatrixPrecomputed (in.data(), out.data(), std::cos (theta), std::sin (theta));
    }

    /**
     * Processes one stereo sample pair through the N=16 Householder FDN.
     */
    inline void processSample (float inL, float inR,
                               float sizeScale,
                               float crossfeedNorm,
                               float modDepthNorm,
                               float& outL, float& outR) noexcept
    {
        const float size = std::clamp (sizeScale, 0.3f, maxSizeScale_);
        const float modExcursionSamples = std::clamp (modDepthNorm, 0.0f, 1.0f) * modExcursionScale_;

        updateGivensCache (crossfeedNorm);

        alignas(32) float delayed[kNumLines];
        alignas(32) float filtered[kNumLines];

        for (size_t i = 0; i < kNumLines; ++i)
        {
            const double nextCos = lfoCos_[i] * lfoIncCos_[i] - lfoSin_[i] * lfoIncSin_[i];
            const double nextSin = lfoSin_[i] * lfoIncCos_[i] + lfoCos_[i] * lfoIncSin_[i];
            lfoCos_[i] = nextCos;
            lfoSin_[i] = nextSin;

            const float modOffset = static_cast<float> (nextSin) * modExcursionSamples;
            const float readDelay = std::max (4.0f, baseDelaySamples_[i] * size + modOffset);
            delayed[i] = delays_[i].readHermite (readDelay);
        }

        absorptionBank_.process16 (delayed, filtered);

        static constexpr float kInvSqrt8 = 0.35355339059327376f;
        outL = ( filtered[0] + filtered[1] - filtered[2] - filtered[3]
               + filtered[4] + filtered[5] - filtered[6] - filtered[7]);
        outR = ( filtered[8]  + filtered[9]  - filtered[10] - filtered[11]
               + filtered[12] + filtered[13] - filtered[14] - filtered[15]);

        alignas(32) float mixed[kNumLines];
        applyFeedbackMatrixPrecomputed (filtered, mixed, cachedGivensCos_, cachedGivensSin_);

        const float injL = inL * kInvSqrt8;
        const float injR = inR * kInvSqrt8;

        for (size_t i = 0; i < kHalfLines; ++i)
        {
            const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
            delays_[i].push              (mixed[i]              + sign * injL);
            delays_[kHalfLines + i].push (mixed[kHalfLines + i] + sign * injR);
        }
    }

    /**
     * Sub-block decoupled SIMD processor (numSamples <= kMaxSubBlock).
     *
     * Key optimizations:
     *  - LFO (<= 2 Hz) advances analytically once per chunk (~1.33 ms @ 48 kHz) and ramps
     *    linearly across the chunk (max phase error < 0.002 samples, -90 dB).
     *  - When the integer delay part stays constant across the chunk (~75-95% of chunks),
     *    the guard-mirrored ring buffer is read sequentially with zero bitmasks or float->int
     *    casts, enabling full SSE2 auto-vectorization of the 4-point Hermite cubic polynomial.
     */
    inline void processBlock (const float* __restrict inL,
                              const float* __restrict inR,
                              float* __restrict outL,
                              float* __restrict outR,
                              int numSamples,
                              float sizeStart,
                              float sizeInc,
                              float crossfeedNorm,
                              float modDepthNorm) noexcept
    {
        const float minSize = std::clamp (std::min (sizeStart, sizeStart + sizeInc * static_cast<float> (numSamples)),
                                          0.3f, maxSizeScale_);
        const float modExcursion = std::clamp (modDepthNorm, 0.0f, 1.0f) * modExcursionScale_;
        const float minReadDelay = std::max (4.0f, minBaseDelaySamples_ * minSize - modExcursion);

        const int maxSafeChunk = std::clamp (static_cast<int> (minReadDelay) - 3, 1, kMaxSubBlock);

        updateGivensCache (crossfeedNorm);
        const float gCos = cachedGivensCos_;
        const float gSin = cachedGivensSin_;

        int offset = 0;
        while (offset < numSamples)
        {
            const int chunk = std::min (maxSafeChunk, numSamples - offset);
            const float invChunk = 1.0f / static_cast<float> (chunk);
            const float sz0 = std::clamp (sizeStart + sizeInc * static_cast<float> (offset), 0.3f, maxSizeScale_);
            const float sz1 = std::clamp (sizeStart + sizeInc * static_cast<float> (offset + chunk), 0.3f, maxSizeScale_);

            alignas(32) float lineRead[kNumLines][kMaxSubBlock];

            // Pass 1: Contiguous SIMD Hermite delay readout per line
            for (size_t i = 0; i < kNumLines; ++i)
            {
                const double oldCos = lfoCos_[i];
                const double oldSin = lfoSin_[i];
                double stepCos, stepSin;
                if (chunk == kMaxSubBlock)
                {
                    stepCos = lfoBlock64Cos_[i];
                    stepSin = lfoBlock64Sin_[i];
                }
                else
                {
                    const double wChunk = lfoOmega_[i] * static_cast<double> (chunk);
                    stepCos = std::cos (wChunk);
                    stepSin = std::sin (wChunk);
                }

                const double newCos = oldCos * stepCos - oldSin * stepSin;
                const double newSin = oldSin * stepCos + oldCos * stepSin;
                lfoCos_[i] = newCos;
                lfoSin_[i] = newSin;

                const float maxD  = delays_[i].getMaxDelay();
                const float baseD = baseDelaySamples_[i];
                const float dStart = std::clamp (baseD * sz0 + static_cast<float> (oldSin) * modExcursion, 4.0f, maxD);
                const float dEnd   = std::clamp (baseD * sz1 + static_cast<float> (newSin) * modExcursion, 4.0f, maxD);
                const float dInc   = (dEnd - dStart) * invChunk;

                const auto dIntStart = static_cast<size_t> (dStart);
                const auto dIntEnd   = static_cast<size_t> (dStart + dInc * static_cast<float> (chunk - 1));

                const float* __restrict buf = delays_[i].data();
                const size_t bufSize = delays_[i].size();
                const size_t mask    = delays_[i].mask();
                const size_t wBase   = delays_[i].writeIndex();
                float* __restrict dst = lineRead[i];

                if (dIntStart == dIntEnd)
                {
                    // Fast SIMD path: constant integer delay across the entire chunk!
                    const size_t startIdx = (wBase - dIntStart) & mask;
                    const float f0 = dStart - static_cast<float> (dIntStart);

                    if (startIdx + static_cast<size_t> (chunk) <= bufSize)
                    {
                        readHermiteSpanLinearRamp (buf + startIdx, dst, chunk, f0, dInc);
                    }
                    else
                    {
                        const int first = static_cast<int> (bufSize - startIdx);
                        readHermiteSpanLinearRamp (buf + startIdx, dst, first, f0, dInc);
                        readHermiteSpanLinearRamp (buf, dst + first, chunk - first,
                                                   f0 + dInc * static_cast<float> (first), dInc);
                    }
                }
                else
                {
                    // Boundary-crossing path (delay crosses an integer sample inside this chunk)
                    float d = dStart;
                    for (int n = 0; n < chunk; ++n)
                    {
                        const auto dInt = static_cast<size_t> (d);
                        const float frac = d - static_cast<float> (dInt);
                        d += dInc;

                        const auto idx0 = static_cast<ptrdiff_t> ((wBase + static_cast<size_t> (n) - dInt) & mask);
                        const float xm1 = buf[idx0 + 1];
                        const float x0  = buf[idx0];
                        const float x1  = buf[idx0 - 1];
                        const float x2  = buf[idx0 - 2];

                        const float c1 = 0.5f * (x1 - xm1);
                        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                        dst[n] = ((c3 * frac + c2) * frac + c1) * frac + x0;
                    }
                }
            }

            // Pass 2 & 3 fused: 16-lane SoA Jot absorption + stereo readout + orthogonal matrix + injection
            static constexpr float kInvSqrt8 = 0.35355339059327376f;
            alignas(32) float in16[kNumLines];
            alignas(32) float filtered[kNumLines];
            alignas(32) float mixed[kNumLines];
            alignas(32) float lineWrite[kNumLines][kMaxSubBlock];

            const float* __restrict chunkInL = inL + offset;
            const float* __restrict chunkInR = inR + offset;
            float* __restrict chunkOutL = outL + offset;
            float* __restrict chunkOutR = outR + offset;

            for (int n = 0; n < chunk; ++n)
            {
                for (size_t i = 0; i < kNumLines; ++i)
                    in16[i] = lineRead[i][n];

                absorptionBank_.process16 (in16, filtered);

                chunkOutL[n] = ( filtered[0] + filtered[1] - filtered[2] - filtered[3]
                               + filtered[4] + filtered[5] - filtered[6] - filtered[7]);
                chunkOutR[n] = ( filtered[8]  + filtered[9]  - filtered[10] - filtered[11]
                               + filtered[12] + filtered[13] - filtered[14] - filtered[15]);

                applyFeedbackMatrixPrecomputed (filtered, mixed, gCos, gSin);

                const float injL = chunkInL[n] * kInvSqrt8;
                const float injR = chunkInR[n] * kInvSqrt8;

                for (size_t i = 0; i < kHalfLines; ++i)
                {
                    const float sign = ((i & 1) == 0) ? 1.0f : -1.0f;
                    lineWrite[i][n]              = mixed[i]              + sign * injL;
                    lineWrite[kHalfLines + i][n] = mixed[kHalfLines + i] + sign * injR;
                }
            }

            // Pass 4: Contiguous bulk write into each of the 16 delay lines
            for (size_t i = 0; i < kNumLines; ++i)
                delays_[i].pushBlock (lineWrite[i], chunk);

            offset += chunk;
        }
    }

    const std::array<float, kNumLines>& getBaseDelaySamples() const noexcept { return baseDelaySamples_; }

private:
    /**
     * Vectorizable 4-point Hermite cubic interpolation over a contiguous span of
     * guard-safe ring buffer samples with linearly ramping fractional offset.
     */
    static inline void readHermiteSpanLinearRamp (const float* __restrict src,
                                                  float* __restrict dst,
                                                  int count,
                                                  float f0,
                                                  float dInc) noexcept
    {
        for (int n = 0; n < count; ++n)
        {
            const float frac = f0 + dInc * static_cast<float> (n);
            const float xm1  = src[n + 1];
            const float x0   = src[n];
            const float x1   = src[n - 1];
            const float x2   = src[n - 2];

            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            dst[n] = ((c3 * frac + c2) * frac + c1) * frac + x0;
        }
    }

    inline void updateGivensCache (float crossfeedNorm) noexcept
    {
        const float cf = std::clamp (crossfeedNorm, 0.0f, 1.0f);
        if (std::abs (cf - cachedCrossfeed_) > 1.0e-6f)
        {
            cachedCrossfeed_ = cf;
            const float theta = cf * static_cast<float> (0.25 * kPi);
            cachedGivensCos_ = std::cos (theta);
            cachedGivensSin_ = std::sin (theta);
        }
    }

    double sampleRate_ = 48000.0;
    float maxSizeScale_ = 2.6f;
    float modExcursionScale_ = 67.2f;
    float minBaseDelaySamples_ = 1000.0f;

    float cachedCrossfeed_ = -1.0f;
    float cachedGivensCos_ = 1.0f;
    float cachedGivensSin_ = 0.0f;

    std::array<DelayLine, kNumLines> delays_;
    JotAbsorptionBank16 absorptionBank_;
    std::array<float, kNumLines> baseDelaySamples_ {};

    std::array<double, kNumLines> lfoRateRatios_ {};
    std::array<double, kNumLines> lfoOmega_ {};
    std::array<double, kNumLines> lfoCos_ {};
    std::array<double, kNumLines> lfoSin_ {};
    std::array<double, kNumLines> lfoIncCos_ {};
    std::array<double, kNumLines> lfoIncSin_ {};
    std::array<double, kNumLines> lfoBlock64Cos_ {};
    std::array<double, kNumLines> lfoBlock64Sin_ {};
};

} // namespace roomhhn16::dsp
