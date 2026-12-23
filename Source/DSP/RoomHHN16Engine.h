#pragma once

#include "AbsorptionFilter.h"
#include "AllpassDiffusor.h"
#include "DelayLine.h"
#include "EarlyReflections.h"
#include "HouseholderFDN.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace roomhhn16::dsp
{

/**
 * Physical room dimension reference: 18.0 m corresponds to nominal FDN scale 1.0
 * (mean free path ~54 ms at c = 343 m/s).
 */
inline constexpr float kNominalRoomMeters = 18.0f;

inline float metersToSizeScale (float roomMeters) noexcept
{
    return std::clamp (roomMeters / kNominalRoomMeters, 0.27f, 2.55f);
}

/**
 * Parameter snapshot passed from AudioProcessor (or test harness) to RoomHHN16Engine.
 */
struct EngineParameters
{
    // Space
    float roomSizeMeters = 15.5f;   // [5.0, 45.0] m
    float preDelayMs     = 10.0f;   // [0.0, 250.0] ms
    float decaySec       = 1.15f;   // [0.2, 70.0] s
    float diffusion      = 0.65f;   // [0.0, 1.0]

    // Absorption / RT60
    float lowDecayMult   = 1.10f;   // [0.25, 2.00]
    float lowXoverHz     = 240.0f;  // [80.0, 800.0] Hz
    float highDecayMult  = 0.45f;   // [0.10, 1.00]
    float highXoverHz    = 4800.0f; // [1500.0, 12000.0] Hz

    // Input Filter (Wet Conditioning)
    float lowCutHz       = 45.0f;   // [20.0, 500.0] Hz
    float highCutHz      = 16000.0f;// [1500.0, 20000.0] Hz

    // Modulation
    float modRateHz      = 0.30f;   // [0.05, 2.00] Hz
    float modDepth       = 0.20f;   // [0.0, 1.0]

    // True-Stereo & Mix
    ERShape erShape      = ERShape::StudioRoom;
    float crossfeed      = 0.35f;   // [0.0, 1.0]
    float erLevel        = 0.50f;   // [0.0, 1.0] ER / Late balance (0 = ER only, 0.5 = Balanced, 1 = Late only)
    float width          = 1.00f;   // [0.0, 1.50]
    float mix            = 0.32f;   // [0.0, 1.0]
};

/**
 * Simple one-pole parameter smoother for click-free real-time modulation,
 * with exact steady-state snapping and sub-block advancement.
 */
class OnePoleSmoother
{
public:
    void prepare (double sampleRate, double timeConstMs) noexcept
    {
        const double tau = std::max (0.0005, timeConstMs * 0.001);
        coeff_ = static_cast<float> (1.0 - std::exp (-1.0 / (tau * sampleRate)));
        decayPerSample_ = 1.0f - coeff_;
    }

    void snap (float value) noexcept
    {
        current_ = value;
        target_ = value;
    }

    void setTarget (float value) noexcept { target_ = value; }

    inline bool isSettled() const noexcept
    {
        return std::abs (target_ - current_) <= 1.0e-6f;
    }

    inline float next() noexcept
    {
        current_ += coeff_ * (target_ - current_);
        if (std::abs (target_ - current_) <= 1.0e-6f)
            current_ = target_;
        return current_;
    }

    /**
     * Advances the smoother by `numSamples` in O(1) for control-rate parameters.
     */
    inline float advance (int numSamples) noexcept
    {
        if (isSettled())
        {
            current_ = target_;
            return current_;
        }
        const float factor = std::pow (decayPerSample_, static_cast<float> (numSamples));
        current_ = target_ + (current_ - target_) * factor;
        if (std::abs (target_ - current_) <= 1.0e-6f)
            current_ = target_;
        return current_;
    }

    float current() const noexcept { return current_; }
    float target() const noexcept { return target_; }

private:
    float coeff_ = 0.01f;
    float decayPerSample_ = 0.99f;
    float current_ = 0.0f;
    float target_ = 0.0f;
};

/**
 * Complete JUCE-independent True-Stereo Reverb DSP Engine for "Room HH-N16".
 *
 * Signal flow (64-sample SIMD sub-block pipeline):
 *   Stereo In -> Wet Input HPF & LPF -> Pre-Delay
 *     -> True-Stereo 3D Image-Source Early Reflections (12 selectable room geometries)
 *     -> Stereo 4-Stage Allpass Diffusor (fed by Pre-Delayed + organic ER bleed)
 *     -> N=16 Permuted Householder FDN + Givens Cross-Feed + SoA Jot RT60 Absorption
 *     -> Calibrated ER/Late Combine -> M/S Width -> Studio Dry/Wet Mix -> Stereo Out
 */
class RoomHHN16Engine
{
public:
    static constexpr float kMaxPreDelayMs = 250.0f;
    static constexpr float kMaxSizeScale  = 2.6f;
    static constexpr int kSubBlockSize    = 64;

    /**
     * Studio-calibrated Dry/Wet Mix law:
     *  - 0%..50%: Dry stays at 1.0 (0 dB) so insert mixing never pulls the dry source
     *             back; Wet ramps linearly for immediate, predictable studio control.
     *  - 50%..100%: Dry smoothly cosine-fades to 0.0 (C^1 continuous at 50%) while
     *               Wet continues smoothly to 1.0 (0 dB Aux Send).
     */
    static inline void computeMixGains (float mixNorm, float& dryGain, float& wetGain) noexcept
    {
        const float m = std::clamp (mixNorm, 0.0f, 1.0f);
        dryGain = (m <= 0.5f) ? 1.0f : std::cos ((m - 0.5f) * static_cast<float> (kPi));
        wetGain = m;
    }

    /**
     * Equal-power ER / Late balance law (matches left-to-right "ER / LATE" label):
     *  - 0.0 (left):   100% Early Reflections (ER = 1, Late = 0)
     *  - 0.5 (center): Balanced ER & Late (constant combined RMS)
     *  - 1.0 (right):  100% Late Reverb (ER = 0, Late = 1)
     */
    static inline void computeErLateGains (float erLateNorm, float& erGain, float& lateGain) noexcept
    {
        const float b = std::clamp (erLateNorm, 0.0f, 1.0f);
        const float angle = b * static_cast<float> (0.5 * kPi);
        erGain   = std::cos (angle);
        lateGain = std::sin (angle);
    }

    /**
     * Gentle decay-energy calibration keeping wet RMS near 0 dB unity across
     * short rooms and long halls so Mix = 25%..35% sits right in the sweet spot.
     */
    static inline float computeLateCalibration (float decaySec) noexcept
    {
        const float d = std::clamp (decaySec, 0.2f, 70.0f);
        return 0.88f * std::pow ((1.5f + 0.7f) / (d + 0.7f), 0.30f);
    }

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sampleRate_ = std::max (sampleRate, 8000.0);
        msToSamples_ = static_cast<float> (sampleRate_ * 0.001);

        const auto maxPreDelaySamples = static_cast<size_t> (
            std::ceil ((kMaxPreDelayMs + 5.0) * 0.001 * sampleRate_)) + kSubBlockSize + 32;
        preDelayL_.prepare (maxPreDelaySamples);
        preDelayR_.prepare (maxPreDelaySamples);

        earlyReflections_.prepare (sampleRate_, kMaxSizeScale);
        diffusor_.prepare (sampleRate_, kMaxSizeScale);
        fdn_.prepare (sampleRate_, kMaxSizeScale);

        sizeSmoother_.prepare (sampleRate_, 45.0);
        preDelaySmoother_.prepare (sampleRate_, 35.0);
        diffusionSmoother_.prepare (sampleRate_, 20.0);
        modDepthSmoother_.prepare (sampleRate_, 20.0);
        crossfeedSmoother_.prepare (sampleRate_, 20.0);
        widthSmoother_.prepare (sampleRate_, 15.0);
        erGainSmoother_.prepare (sampleRate_, 15.0);
        lateGainSmoother_.prepare (sampleRate_, 15.0);
        dryGainSmoother_.prepare (sampleRate_, 15.0);
        wetGainSmoother_.prepare (sampleRate_, 15.0);

        // Meter smoothing (~80 ms RMS/correlation integration)
        meterCoeff_ = static_cast<float> (1.0 - std::exp (-1.0 / (0.080 * sampleRate_)));

        lastParams_ = EngineParameters {};
        applyParameters (lastParams_, true);
        reset();
    }

    void reset() noexcept
    {
        preDelayL_.reset();
        preDelayR_.reset();
        inputHpfL_.reset();
        inputHpfR_.reset();
        inputLpfL_.reset();
        inputLpfR_.reset();
        earlyReflections_.reset();
        diffusor_.reset();
        fdn_.reset();

        meterEnvL_ = 0.0f;
        meterEnvR_ = 0.0f;
        corrNum_ = 0.0f;
        corrDenL_ = 1.0e-9f;
        corrDenR_ = 1.0e-9f;

        outLevelL_.store (0.0f, std::memory_order_relaxed);
        outLevelR_.store (0.0f, std::memory_order_relaxed);
        stereoCorrelation_.store (0.0f, std::memory_order_relaxed);
    }

    /**
     * Updates target parameters. Trigonometric gain laws (ER/Late & Dry/Wet) are
     * evaluated once here per block and smoothed linearly in the audio loop.
     */
    void applyParameters (const EngineParameters& params, bool snapImmediately = false) noexcept
    {
        const float sizeScale = metersToSizeScale (params.roomSizeMeters);

        if (snapImmediately || std::abs (params.decaySec - lastParams_.decaySec) > 1.0e-5f)
            cachedLateCalib_ = computeLateCalibration (params.decaySec);

        float targetErGain = 0.7071f, targetLateGain = 0.7071f;
        computeErLateGains (params.erLevel, targetErGain, targetLateGain);
        targetErGain   *= 1.65f;
        targetLateGain *= cachedLateCalib_;

        float targetDryGain = 1.0f, targetWetGain = 0.0f;
        computeMixGains (params.mix, targetDryGain, targetWetGain);

        if (snapImmediately)
        {
            sizeSmoother_.snap (sizeScale);
            preDelaySmoother_.snap (params.preDelayMs);
            diffusionSmoother_.snap (params.diffusion);
            modDepthSmoother_.snap (params.modDepth);
            crossfeedSmoother_.snap (params.crossfeed);
            widthSmoother_.snap (params.width);
            erGainSmoother_.snap (targetErGain);
            lateGainSmoother_.snap (targetLateGain);
            dryGainSmoother_.snap (targetDryGain);
            wetGainSmoother_.snap (targetWetGain);
        }
        else
        {
            sizeSmoother_.setTarget (sizeScale);
            preDelaySmoother_.setTarget (params.preDelayMs);
            diffusionSmoother_.setTarget (params.diffusion);
            modDepthSmoother_.setTarget (params.modDepth);
            crossfeedSmoother_.setTarget (params.crossfeed);
            widthSmoother_.setTarget (params.width);
            erGainSmoother_.setTarget (targetErGain);
            lateGainSmoother_.setTarget (targetLateGain);
            dryGainSmoother_.setTarget (targetDryGain);
            wetGainSmoother_.setTarget (targetWetGain);
        }

        earlyReflections_.setShape (params.erShape, snapImmediately);

        const bool filterDirty = snapImmediately
            || std::abs (params.decaySec - lastParams_.decaySec) > 1.0e-5f
            || std::abs (params.lowDecayMult - lastParams_.lowDecayMult) > 1.0e-5f
            || std::abs (params.lowXoverHz - lastParams_.lowXoverHz) > 1.0e-3f
            || std::abs (params.highDecayMult - lastParams_.highDecayMult) > 1.0e-5f
            || std::abs (params.highXoverHz - lastParams_.highXoverHz) > 1.0e-3f
            || std::abs (sizeSmoother_.current() - lastAbsorptionSize_) > 2.0e-3f;

        if (filterDirty)
        {
            lastAbsorptionSize_ = sizeSmoother_.current();
            fdn_.updateAbsorption (lastAbsorptionSize_,
                                   params.decaySec,
                                   params.lowDecayMult,
                                   params.lowXoverHz,
                                   params.highDecayMult,
                                   params.highXoverHz);
        }

        if (snapImmediately || std::abs (params.lowCutHz - lastParams_.lowCutHz) > 1.0e-3f)
        {
            inputHpfL_.setCutoff (sampleRate_, params.lowCutHz);
            inputHpfR_.setCutoff (sampleRate_, params.lowCutHz);
        }

        if (snapImmediately || std::abs (params.highCutHz - lastParams_.highCutHz) > 1.0e-3f)
        {
            inputLpfL_.setCutoff (sampleRate_, params.highCutHz);
            inputLpfR_.setCutoff (sampleRate_, params.highCutHz);
        }

        if (snapImmediately || std::abs (params.modRateHz - lastParams_.modRateHz) > 1.0e-5f)
        {
            fdn_.updateModRate (params.modRateHz);
        }

        lastParams_ = params;
    }

    /**
     * Processes a stereo block in place using 64-sample L1-cache-resident sub-blocks.
     */
    void processBlock (float* __restrict leftChannel,
                       float* __restrict rightChannel,
                       int numSamples,
                       const EngineParameters& params) noexcept
    {
        applyParameters (params, false);
        fdn_.renormalizeLFOs();

        alignas(32) float filtL[kSubBlockSize];
        alignas(32) float filtR[kSubBlockSize];
        alignas(32) float preL[kSubBlockSize];
        alignas(32) float preR[kSubBlockSize];
        alignas(32) float erL[kSubBlockSize];
        alignas(32) float erR[kSubBlockSize];
        alignas(32) float diffL[kSubBlockSize];
        alignas(32) float diffR[kSubBlockSize];
        alignas(32) float lateL[kSubBlockSize];
        alignas(32) float lateR[kSubBlockSize];

        const float mCoeff = meterCoeff_;
        float envL  = meterEnvL_;
        float envR  = meterEnvR_;
        float cNum  = corrNum_;
        float cDenL = corrDenL_;
        float cDenR = corrDenR_;

        int offset = 0;
        while (offset < numSamples)
        {
            const int chunk = std::min (kSubBlockSize, numSamples - offset);
            float* __restrict dryL = leftChannel  + offset;
            float* __restrict dryR = rightChannel + offset;

            // Advance control-rate smoothers across this sub-block
            const float sizeStart = sizeSmoother_.current();
            const float sizeEnd   = sizeSmoother_.advance (chunk);
            const float sizeInc   = (sizeEnd - sizeStart) / static_cast<float> (chunk);
            const float sizeMid   = 0.5f * (sizeStart + sizeEnd);

            const float diffusion = diffusionSmoother_.advance (chunk);
            const float modDepth  = modDepthSmoother_.advance (chunk);
            const float crossfeed = crossfeedSmoother_.advance (chunk);

            if (std::abs (sizeEnd - lastAbsorptionSize_) > 1.5e-3f)
            {
                lastAbsorptionSize_ = sizeEnd;
                fdn_.updateAbsorption (sizeEnd,
                                       lastParams_.decaySec,
                                       lastParams_.lowDecayMult,
                                       lastParams_.lowXoverHz,
                                       lastParams_.highDecayMult,
                                       lastParams_.highXoverHz);
            }

            // 1. Wet input filter conditioning (Low Cut HPF + High Cut LPF)
            inputHpfL_.processBlock (dryL, filtL, chunk);
            inputHpfR_.processBlock (dryR, filtR, chunk);
            inputLpfL_.processBlockInPlace (filtL, chunk);
            inputLpfR_.processBlockInPlace (filtR, chunk);

            // 2. Stereo Pre-Delay (steady fast-path vs per-sample smooth sweep)
            if (preDelaySmoother_.isSettled())
            {
                const float preSamples = preDelaySmoother_.current() * msToSamples_;
                const size_t wBeforeL = preDelayL_.writeIndex();
                const size_t wBeforeR = preDelayR_.writeIndex();
                preDelayL_.pushBlock (filtL, chunk);
                preDelayR_.pushBlock (filtR, chunk);

                if (preSamples < 1.0f)
                {
                    for (int n = 0; n < chunk; ++n)
                    {
                        preL[n] = filtL[n];
                        preR[n] = filtR[n];
                    }
                }
                else
                {
                    const float clamped = std::clamp (preSamples, 1.0f, preDelayL_.getMaxDelay());
                    const auto dInt = static_cast<size_t> (clamped);
                    const float frac = clamped - static_cast<float> (dInt);
                    const float w0 = 1.0f - frac;
                    const float w1 = frac;

                    const float* __restrict pL = preDelayL_.data();
                    const float* __restrict pR = preDelayR_.data();
                    const size_t mL = preDelayL_.mask();
                    const size_t mR = preDelayR_.mask();
                    const size_t startL = (wBeforeL + 1 - dInt) & mL;
                    const size_t startR = (wBeforeR + 1 - dInt) & mR;

                    for (int n = 0; n < chunk; ++n)
                    {
                        const auto iL = static_cast<ptrdiff_t> ((startL + static_cast<size_t> (n)) & mL);
                        const auto iR = static_cast<ptrdiff_t> ((startR + static_cast<size_t> (n)) & mR);
                        preL[n] = pL[iL] * w0 + pL[iL - 1] * w1;
                        preR[n] = pR[iR] * w0 + pR[iR - 1] * w1;
                    }
                }
            }
            else
            {
                for (int n = 0; n < chunk; ++n)
                {
                    const float preSamples = preDelaySmoother_.next() * msToSamples_;
                    preDelayL_.push (filtL[n]);
                    preDelayR_.push (filtR[n]);
                    if (preSamples >= 1.0f)
                    {
                        preL[n] = preDelayL_.readLinear (preSamples);
                        preR[n] = preDelayR_.readLinear (preSamples);
                    }
                    else
                    {
                        preL[n] = filtL[n];
                        preR[n] = filtR[n];
                    }
                }
            }

            // 3. True-Stereo Early Reflections (block-vectorized 42-tap 3D Image-Source)
            earlyReflections_.processBlock (preL, preR, erL, erR, chunk, sizeMid, crossfeed);

            // 4. Feed True-Stereo Allpass Diffusor (independent of ER/Late balance knob)
            for (int n = 0; n < chunk; ++n)
            {
                diffL[n] = preL[n] * 0.88f + erL[n] * 0.18f;
                diffR[n] = preR[n] * 0.88f + erR[n] * 0.18f;
            }
            diffusor_.processBlock (diffL, diffR, chunk, sizeMid, diffusion);

            // 5. N=16 Permuted Householder FDN with Givens Cross-Feed (decoupled SoA SIMD)
            fdn_.processBlock (diffL, diffR, lateL, lateR, chunk,
                               sizeStart, sizeInc, crossfeed, modDepth);

            // 6-9. Combine ER/Late, M/S Width, Studio Dry/Wet Mix & Real-Time Meters
            const bool gainsSettled = erGainSmoother_.isSettled()
                                   && lateGainSmoother_.isSettled()
                                   && widthSmoother_.isSettled()
                                   && dryGainSmoother_.isSettled()
                                   && wetGainSmoother_.isSettled();

            if (gainsSettled)
            {
                const float erG    = erGainSmoother_.current();
                const float lateG  = lateGainSmoother_.current();
                const float width  = widthSmoother_.current();
                const float dryG   = dryGainSmoother_.current();
                const float wetG   = wetGainSmoother_.current();
                const float wPlus  = 0.5f * (1.0f + width);
                const float wMinus = 0.5f * (1.0f - width);

                for (int n = 0; n < chunk; ++n)
                {
                    const float rawWetL = erL[n] * erG + lateL[n] * lateG;
                    const float rawWetR = erR[n] * erG + lateR[n] * lateG;

                    const float wetL = rawWetL * wPlus + rawWetR * wMinus;
                    const float wetR = rawWetR * wPlus + rawWetL * wMinus;

                    const float outL = dryL[n] * dryG + wetL * wetG;
                    const float outR = dryR[n] * dryG + wetR * wetG;

                    dryL[n] = outL;
                    dryR[n] = outR;

                    envL  += mCoeff * (outL * outL - envL);
                    envR  += mCoeff * (outR * outR - envR);
                    cNum  += mCoeff * (wetL * wetR - cNum);
                    cDenL += mCoeff * (wetL * wetL - cDenL);
                    cDenR += mCoeff * (wetR * wetR - cDenR);
                }
            }
            else
            {
                for (int n = 0; n < chunk; ++n)
                {
                    const float erG   = erGainSmoother_.next();
                    const float lateG = lateGainSmoother_.next();
                    const float width = widthSmoother_.next();
                    const float dryG  = dryGainSmoother_.next();
                    const float wetG  = wetGainSmoother_.next();

                    const float rawWetL = erL[n] * erG + lateL[n] * lateG;
                    const float rawWetR = erR[n] * erG + lateR[n] * lateG;

                    const float mid  = 0.5f * (rawWetL + rawWetR);
                    const float side = 0.5f * (rawWetL - rawWetR) * width;
                    const float wetL = mid + side;
                    const float wetR = mid - side;

                    const float outL = dryL[n] * dryG + wetL * wetG;
                    const float outR = dryR[n] * dryG + wetR * wetG;

                    dryL[n] = outL;
                    dryR[n] = outR;

                    envL  += mCoeff * (outL * outL - envL);
                    envR  += mCoeff * (outR * outR - envR);
                    cNum  += mCoeff * (wetL * wetR - cNum);
                    cDenL += mCoeff * (wetL * wetL - cDenL);
                    cDenR += mCoeff * (wetR * wetR - cDenR);
                }
            }

            offset += chunk;
        }

        meterEnvL_ = envL;
        meterEnvR_ = envR;
        corrNum_   = cNum;
        corrDenL_  = cDenL;
        corrDenR_  = cDenR;

        outLevelL_.store (std::sqrt (std::max (0.0f, envL)), std::memory_order_relaxed);
        outLevelR_.store (std::sqrt (std::max (0.0f, envR)), std::memory_order_relaxed);

        const float denom = std::sqrt (std::max (1.0e-12f, cDenL * cDenR));
        const float corr = (denom > 1.0e-5f) ? std::clamp (cNum / denom, -1.0f, 1.0f) : 0.0f;
        stereoCorrelation_.store (corr, std::memory_order_relaxed);
    }

    float getOutputLevelL() const noexcept { return outLevelL_.load (std::memory_order_relaxed); }
    float getOutputLevelR() const noexcept { return outLevelR_.load (std::memory_order_relaxed); }
    float getStereoCorrelation() const noexcept { return stereoCorrelation_.load (std::memory_order_relaxed); }

    double getSampleRate() const noexcept { return sampleRate_; }

private:
    double sampleRate_ = 48000.0;
    float msToSamples_ = 48.0f;
    float lastAbsorptionSize_ = 1.0f;
    float cachedLateCalib_ = 0.88f;
    EngineParameters lastParams_;

    DelayLine preDelayL_;
    DelayLine preDelayR_;
    HighPassBiquad inputHpfL_;
    HighPassBiquad inputHpfR_;
    LowPassBiquad inputLpfL_;
    LowPassBiquad inputLpfR_;

    TrueStereoEarlyReflections earlyReflections_;
    StereoAllpassDiffusor diffusor_;
    HouseholderFDN fdn_;

    OnePoleSmoother sizeSmoother_;
    OnePoleSmoother preDelaySmoother_;
    OnePoleSmoother diffusionSmoother_;
    OnePoleSmoother modDepthSmoother_;
    OnePoleSmoother crossfeedSmoother_;
    OnePoleSmoother widthSmoother_;
    OnePoleSmoother erGainSmoother_;
    OnePoleSmoother lateGainSmoother_;
    OnePoleSmoother dryGainSmoother_;
    OnePoleSmoother wetGainSmoother_;

    float meterCoeff_ = 0.001f;
    float meterEnvL_ = 0.0f;
    float meterEnvR_ = 0.0f;
    float corrNum_ = 0.0f;
    float corrDenL_ = 1.0e-9f;
    float corrDenR_ = 1.0e-9f;

    std::atomic<float> outLevelL_ { 0.0f };
    std::atomic<float> outLevelR_ { 0.0f };
    std::atomic<float> stereoCorrelation_ { 0.0f };
};

} // namespace roomhhn16::dsp
