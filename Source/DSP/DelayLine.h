#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace roomhhn16::dsp
{

/**
 * Utility helpers for selecting mutually coprime delay line lengths
 * scaled cleanly to arbitrary sample rates.
 */
inline bool isPrime (int n) noexcept
{
    if (n < 2) return false;
    if (n == 2 || n == 3) return true;
    if (n % 2 == 0 || n % 3 == 0) return false;
    for (int i = 5; i * i <= n; i += 6)
    {
        if (n % i == 0 || n % (i + 2) == 0)
            return false;
    }
    return true;
}

inline int nearestUniquePrime (int target, const std::vector<int>& usedPrimes)
{
    target = std::max (target, 11);
    auto isUsed = [&usedPrimes] (int candidate)
    {
        return std::find (usedPrimes.begin(), usedPrimes.end(), candidate) != usedPrimes.end();
    };

    if (isPrime (target) && ! isUsed (target))
        return target;

    for (int offset = 1; offset < 4096; ++offset)
    {
        if (target + offset >= 11 && isPrime (target + offset) && ! isUsed (target + offset))
            return target + offset;
        if (target - offset >= 11 && isPrime (target - offset) && ! isUsed (target - offset))
            return target - offset;
    }
    return target;
}

/**
 * Lock-free, power-of-two circular delay line with 4-sample mirrored guard zones
 * before index 0 and after index (size - 1).
 *
 * The mirrored guards guarantee that for any idx in [0, size - 1]:
 *   data[idx - 2], data[idx - 1], data[idx], data[idx + 1]
 * are always valid, contiguous samples without extra wraparound bitmasks.
 */
class DelayLine
{
public:
    static constexpr size_t kGuard = 4;

    DelayLine() = default;

    void prepare (size_t maxDelaySamples)
    {
        size_t size = 16;
        const size_t required = maxDelaySamples + 8;
        while (size < required)
            size <<= 1;

        size_ = size;
        mask_ = size - 1;
        buffer_.assign (size + 2 * kGuard, 0.0f);
        data_ = buffer_.data() + kGuard;
        writeIndex_ = 0;
        maxDelay_ = static_cast<float> (size - 5);
    }

    void reset() noexcept
    {
        std::fill (buffer_.begin(), buffer_.end(), 0.0f);
        writeIndex_ = 0;
    }

    inline void push (float sample) noexcept
    {
        const size_t w = writeIndex_;
        data_[w] = sample;
        if (w < kGuard)
            data_[w + size_] = sample;
        if (w >= size_ - kGuard)
            data_[static_cast<ptrdiff_t> (w) - static_cast<ptrdiff_t> (size_)] = sample;
        writeIndex_ = (w + 1) & mask_;
    }

    /**
     * Pushes a contiguous block of `numSamples` samples with minimal wrap logic
     * and updates both 4-sample guard zones.
     */
    inline void pushBlock (const float* src, int numSamples) noexcept
    {
        const size_t count = static_cast<size_t> (numSamples);
        const size_t w = writeIndex_;
        const size_t first = std::min (count, size_ - w);

        std::memcpy (data_ + w, src, first * sizeof (float));
        if (count > first)
            std::memcpy (data_, src + first, (count - first) * sizeof (float));

        // Sync prefix/suffix guards if the written span touched either boundary
        if (w < kGuard || count > first)
        {
            for (size_t k = 0; k < kGuard; ++k)
                data_[size_ + k] = data_[k];
        }
        if (w + first >= size_ - kGuard || count > first)
        {
            for (size_t k = 0; k < kGuard; ++k)
                data_[static_cast<ptrdiff_t> (k) - static_cast<ptrdiff_t> (kGuard)] = data_[size_ - kGuard + k];
        }

        writeIndex_ = (w + count) & mask_;
    }

    /**
     * Read sample delayed by integer `delaySamples` (1 = most recently pushed sample).
     */
    inline float readInteger (size_t delaySamples) const noexcept
    {
        const size_t idx = (writeIndex_ - delaySamples) & mask_;
        return data_[idx];
    }

    /**
     * Linear interpolation read using a single mask thanks to the guard zone.
     */
    inline float readLinear (float delaySamples) const noexcept
    {
        const float clamped = std::clamp (delaySamples, 1.0f, maxDelay_);
        const auto dInt = static_cast<size_t> (clamped);
        const float frac = clamped - static_cast<float> (dInt);

        const size_t idx0 = (writeIndex_ - dInt) & mask_;
        const float y0 = data_[idx0];
        const float y1 = data_[static_cast<ptrdiff_t> (idx0) - 1];
        return y0 + frac * (y1 - y0);
    }

    /**
     * Precomputed linear read avoiding clamp and float->int conversions.
     */
    inline float readLinearPrecomputed (size_t dInt, float frac) const noexcept
    {
        const size_t idx0 = (writeIndex_ - dInt) & mask_;
        const float y0 = data_[idx0];
        const float y1 = data_[static_cast<ptrdiff_t> (idx0) - 1];
        return y0 + frac * (y1 - y0);
    }

    /**
     * 4-point, 3rd-order Hermite cubic interpolation (single bitmask via guards).
     * Preserves high frequencies cleanly under continuous delay modulation.
     */
    inline float readHermite (float delaySamples) const noexcept
    {
        const float clamped = std::clamp (delaySamples, 2.0f, maxDelay_);
        const auto dInt = static_cast<size_t> (clamped);
        const float frac = clamped - static_cast<float> (dInt);

        const auto idx0 = static_cast<ptrdiff_t> ((writeIndex_ - dInt) & mask_);
        const float xm1 = data_[idx0 + 1];
        const float x0  = data_[idx0];
        const float x1  = data_[idx0 - 1];
        const float x2  = data_[idx0 - 2];

        const float c0 = x0;
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    /**
     * Direct guard-safe raw accessors for block-vectorized DSP engines.
     */
    inline const float* data() const noexcept { return data_; }
    inline float* data() noexcept { return data_; }
    inline size_t size() const noexcept { return size_; }
    inline size_t mask() const noexcept { return mask_; }
    inline size_t writeIndex() const noexcept { return writeIndex_; }
    inline float getMaxDelay() const noexcept { return maxDelay_; }

private:
    std::vector<float> buffer_;
    float* data_ = nullptr;
    size_t size_ = 0;
    size_t mask_ = 0;
    size_t writeIndex_ = 0;
    float maxDelay_ = 1.0f;
};

} // namespace roomhhn16::dsp
