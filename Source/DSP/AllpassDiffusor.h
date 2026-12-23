#pragma once

#include "DelayLine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace roomhhn16::dsp
{

/**
 * Single Schroeder allpass section with smooth fractional delay readout.
 * Transfer function: H(z) = (-g + z^-M) / (1 - g * z^-M)
 * Strictly allpass (unity magnitude at all frequencies) for |g| < 1.
 */
class AllpassSection
{
public:
    void prepare (double sampleRate, float baseDelayMs, float maxSizeScale)
    {
        sampleRate_ = sampleRate;
        baseDelaySamples_ = std::max (8.0f, static_cast<float> (baseDelayMs * 0.001 * sampleRate));
        const auto maxDelay = static_cast<size_t> (std::ceil (baseDelaySamples_ * maxSizeScale)) + 16;
        delay_.prepare (maxDelay);
        cachedSize_ = -1.0f;
    }

    void reset() noexcept { delay_.reset(); }

    inline float process (float input, float sizeScale, float g) noexcept
    {
        if (std::abs (sizeScale - cachedSize_) > 1.0e-5f)
            updateCachedDelay (sizeScale);

        const float delayed = delay_.readLinearPrecomputed (cachedInt_, cachedFrac_);
        const float v = input + g * delayed;
        delay_.push (v);
        return delayed - g * v;
    }

    inline void processBlock (float* __restrict buf, int numSamples, float sizeScale, float g) noexcept
    {
        if (std::abs (sizeScale - cachedSize_) > 1.0e-5f)
            updateCachedDelay (sizeScale);

        const size_t dInt = cachedInt_;
        const float frac  = cachedFrac_;

        // For short chunks (< dInt), we can still keep buffer pointers & guard-safe
        // single-mask reads hot in registers while preserving exact sample-by-sample order.
        for (int n = 0; n < numSamples; ++n)
        {
            const float x = buf[n];
            const float delayed = delay_.readLinearPrecomputed (dInt, frac);
            const float v = x + g * delayed;
            delay_.push (v);
            buf[n] = delayed - g * v;
        }
    }

private:
    inline void updateCachedDelay (float sizeScale) noexcept
    {
        cachedSize_ = sizeScale;
        const float clamped = std::clamp (baseDelaySamples_ * sizeScale, 1.0f, delay_.getMaxDelay());
        cachedInt_  = static_cast<size_t> (clamped);
        cachedFrac_ = clamped - static_cast<float> (cachedInt_);
    }

    double sampleRate_ = 48000.0;
    float baseDelaySamples_ = 128.0f;
    float cachedSize_ = -1.0f;
    size_t cachedInt_ = 128;
    float cachedFrac_ = 0.0f;
    DelayLine delay_;
};

/**
 * True-Stereo 4-stage Allpass Input Diffusor.
 * Left and Right channels use independent, mutually incommensurate prime delay
 * lengths to build rapid echo density without introducing L/R correlation.
 */
class StereoAllpassDiffusor
{
public:
    static constexpr size_t kNumStages = 4;

    void prepare (double sampleRate, float maxSizeScale = 2.6f)
    {
        // Base delay times in ms (incommensurate across stages and L/R)
        static constexpr std::array<float, kNumStages> kBaseMsL = { 1.93f, 3.31f, 5.47f, 8.83f };
        static constexpr std::array<float, kNumStages> kBaseMsR = { 2.27f, 3.89f, 6.13f, 9.67f };

        std::vector<int> usedPrimes;
        for (size_t i = 0; i < kNumStages; ++i)
        {
            const int pL = nearestUniquePrime (static_cast<int> (std::round (kBaseMsL[i] * 0.001 * sampleRate)), usedPrimes);
            usedPrimes.push_back (pL);
            const int pR = nearestUniquePrime (static_cast<int> (std::round (kBaseMsR[i] * 0.001 * sampleRate)), usedPrimes);
            usedPrimes.push_back (pR);

            stagesL_[i].prepare (sampleRate, static_cast<float> (pL * 1000.0 / sampleRate), maxSizeScale);
            stagesR_[i].prepare (sampleRate, static_cast<float> (pR * 1000.0 / sampleRate), maxSizeScale);
        }
    }

    void reset() noexcept
    {
        for (size_t i = 0; i < kNumStages; ++i)
        {
            stagesL_[i].reset();
            stagesR_[i].reset();
        }
    }

    /**
     * Processes one stereo sample pair in place.
     * `diffusionNorm` in [0, 1] maps smoothly to allpass coefficients up to 0.70.
     */
    inline void processSample (float& left, float& right, float sizeScale, float diffusionNorm) noexcept
    {
        const float effSize = 0.55f + 0.45f * std::clamp (sizeScale, 0.3f, 2.5f);
        const float d = std::clamp (diffusionNorm, 0.0f, 1.0f);

        static constexpr std::array<float, kNumStages> kTaper = { 0.70f, 0.66f, 0.60f, 0.54f };
        for (size_t i = 0; i < kNumStages; ++i)
        {
            const float g = kTaper[i] * d;
            left  = stagesL_[i].process (left,  effSize, g);
            right = stagesR_[i].process (right, effSize, g);
        }
    }

    /**
     * Processes a stereo sub-block in place, keeping each allpass delay buffer hot in L1 cache.
     */
    inline void processBlock (float* __restrict left, float* __restrict right,
                              int numSamples, float sizeScale, float diffusionNorm) noexcept
    {
        const float effSize = 0.55f + 0.45f * std::clamp (sizeScale, 0.3f, 2.5f);
        const float d = std::clamp (diffusionNorm, 0.0f, 1.0f);

        static constexpr std::array<float, kNumStages> kTaper = { 0.70f, 0.66f, 0.60f, 0.54f };
        for (size_t i = 0; i < kNumStages; ++i)
        {
            const float g = kTaper[i] * d;
            stagesL_[i].processBlock (left,  numSamples, effSize, g);
            stagesR_[i].processBlock (right, numSamples, effSize, g);
        }
    }

private:
    std::array<AllpassSection, kNumStages> stagesL_;
    std::array<AllpassSection, kNumStages> stagesR_;
};

} // namespace roomhhn16::dsp
