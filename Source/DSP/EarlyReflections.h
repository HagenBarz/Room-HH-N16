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
 * 12 physically grounded 3D room geometries for the True-Stereo Image-Source
 * Early Reflections engine (21 spatialized taps per stereo input = 42 total).
 */
enum class ERShape : int
{
    CloseBooth     = 0,
    TiledRoom      = 1,
    StudioRoom     = 2,
    JazzClub       = 3,
    EchoChamber    = 4,
    WideStage      = 5,
    ScoringStage   = 6,
    ShoeboxHall    = 7,
    CathedralNave  = 8,
    BackwallSlap   = 9,
    ConcreteGarage = 10,
    OpenCourtyard  = 11,
    Count          = 12
};

inline constexpr std::array<const char*, static_cast<size_t> (ERShape::Count)> kERShapeNames = {
    "Close Booth",
    "Tiled Room",
    "Studio Room",
    "Jazz Club",
    "Echo Chamber",
    "Wide Stage",
    "Scoring Stage",
    "Shoebox Hall",
    "Cathedral Nave",
    "Backwall Slap",
    "Concrete Garage",
    "Open Courtyard"
};

/**
 * Spatial tap descriptor computed from a 3D image source.
 * Used both by the real-time DSP and by the UI Envelope Visualizer.
 */
struct EarlyTapSpec
{
    float timeMs     = 5.0f;  // Arrival time relative to direct sound at nominal Size (18 m)
    float gainL      = 0.0f;  // Signed amplitude at Left ear
    float gainR      = 0.0f;  // Signed amplitude at Right ear
    float itdLms     = 0.0f;  // Extra acoustic arrival delay to Left ear (ms)
    float itdRms     = 0.0f;  // Extra acoustic arrival delay to Right ear (ms)
};

struct ERPattern
{
    static constexpr size_t kTapsPerChannel = 21;

    std::array<EarlyTapSpec, kTapsPerChannel> tapsL {};
    std::array<EarlyTapSpec, kTapsPerChannel> tapsR {};
    float normGain        = 1.0f;
    float ipsiCutoffHz    = 11500.0f;
    float contraCutoffHz  = 5200.0f;
};

/**
 * Physical 3D shoebox specification for Allen & Berkley Image-Source synthesis.
 */
struct RoomGeometrySpec
{
    float widthM;       // X dimension (Left-Right)
    float depthM;       // Y dimension (Front-Back)
    float heightM;      // Z dimension (Floor-Ceiling)

    float srcOffsetX;   // Half stereo source spread from room centerline (m)
    float srcY;         // Source distance from front wall (m)
    float srcZ;         // Source height above floor (m)

    float listX;        // Listener lateral offset from centerline (m)
    float listY;        // Listener distance from front wall (m)
    float listZ;        // Listener ear height (m)

    float reflSide;     // Side wall reflection coefficient (0..1)
    float reflFront;    // Front wall reflection coefficient
    float reflBack;     // Rear wall reflection coefficient
    float reflFloor;    // Floor reflection coefficient
    float reflCeiling;  // Ceiling reflection coefficient

    float ipsiCutoffHz;
    float contraCutoffHz;
};

namespace detail
{

inline float imageCoord (int n, float pos, float length) noexcept
{
    return ((n & 1) == 0) ? (static_cast<float> (n) * length + pos)
                          : (static_cast<float> (n + 1) * length - pos);
}

inline void countWallHits (int n, int& hitsMinWall, int& hitsMaxWall) noexcept
{
    hitsMinWall = 0;
    hitsMaxWall = 0;
    if (n > 0)
    {
        hitsMaxWall = (n + 1) / 2;
        hitsMinWall = n / 2;
    }
    else if (n < 0)
    {
        const int m = -n;
        hitsMinWall = (m + 1) / 2;
        hitsMaxWall = m / 2;
    }
}

inline std::array<EarlyTapSpec, ERPattern::kTapsPerChannel> generateImageSourceTaps (
    const RoomGeometrySpec& room,
    float sx, float sy, float sz,
    float rx, float ry, float rz)
{
    constexpr float kSpeedOfSound = 343.0f;
    constexpr float kEarSpacingM  = 0.18f;

    const float dx0 = sx - rx;
    const float dy0 = sy - ry;
    const float dz0 = sz - rz;
    const float directDist = std::max (0.4f, std::sqrt (dx0 * dx0 + dy0 * dy0 + dz0 * dz0));

    struct Candidate
    {
        EarlyTapSpec tap;
        float energy;
    };

    std::vector<Candidate> candidates;
    candidates.reserve (256);

    // Enumerate 1st-, 2nd-, and 3rd-order 3D image sources
    for (int nx = -3; nx <= 3; ++nx)
    {
        for (int ny = -3; ny <= 3; ++ny)
        {
            for (int nz = -3; nz <= 3; ++nz)
            {
                const int order = std::abs (nx) + std::abs (ny) + std::abs (nz);
                if (order == 0 || order > 3)
                    continue;

                const float ix = imageCoord (nx, sx, room.widthM);
                const float iy = imageCoord (ny, sy, room.depthM);
                const float iz = imageCoord (nz, sz, room.heightM);

                const float vx = ix - rx;
                const float vy = iy - ry;
                const float vz = iz - rz;
                const float dist = std::sqrt (vx * vx + vy * vy + vz * vz);
                const float deltaDist = dist - directDist;
                if (deltaDist <= 0.45f)
                    continue;

                const float timeMs = (deltaDist / kSpeedOfSound) * 1000.0f;
                if (timeMs > 155.0f)
                    continue;

                int xMin = 0, xMax = 0, yMin = 0, yMax = 0, zMin = 0, zMax = 0;
                countWallHits (nx, xMin, xMax);
                countWallHits (ny, yMin, yMax);
                countWallHits (nz, zMin, zMax);

                // Skip reflections off an open/missing boundary (e.g. Open Courtyard ceiling = 0)
                if ((zMax > 0 && room.reflCeiling <= 0.001f)
                 || (yMax > 0 && room.reflBack    <= 0.001f)
                 || (yMin > 0 && room.reflFront   <= 0.001f))
                    continue;

                auto wallPow = [] (float r, int hits) noexcept -> float
                {
                    return (hits <= 0) ? 1.0f : std::pow (r, static_cast<float> (hits));
                };

                const float reflGain =
                    wallPow (room.reflSide,    xMin + xMax)
                  * wallPow (room.reflFront,   yMin)
                  * wallPow (room.reflBack,    yMax)
                  * wallPow (room.reflFloor,   zMin)
                  * wallPow (room.reflCeiling, zMax);

                // Inverse-distance law relative to direct path (softly bounded for close mic)
                const float distAtten = std::min (1.0f, (directDist + 0.9f) / (dist + 0.9f));
                const float mag = reflGain * distAtten;
                if (mag < 0.015f)
                    continue;

                // Azimuth sin(phi) in [-1 (Left), +1 (Right)]
                const float horizDist = std::sqrt (vx * vx + vy * vy + 1.0e-6f);
                const float sinAz = std::clamp (vx / horizDist, -1.0f, 1.0f);

                // Acoustic ILD pan (energy-preserving: wL^2 + wR^2 = 1)
                const float wL = std::sqrt (0.5f * (1.0f - 0.84f * sinAz));
                const float wR = std::sqrt (0.5f * (1.0f + 0.84f * sinAz));

                // Physical interaural time delay (Woodworth approximation)
                const float itdTotalMs = (kEarSpacingM / kSpeedOfSound) * 1000.0f * std::abs (sinAz);
                const float itdL = (sinAz > 0.0f) ? itdTotalMs : 0.0f;
                const float itdR = (sinAz < 0.0f) ? itdTotalMs : 0.0f;

                // Deterministic alternating phase polarity to avoid low-frequency comb buildup
                const int hash = (nx * 7 + ny * 13 + nz * 19 + order);
                const float sign = ((hash & 1) == 0) ? 1.0f : -1.0f;

                EarlyTapSpec tap;
                tap.timeMs = timeMs;
                tap.gainL  = sign * mag * wL;
                tap.gainR  = sign * mag * wR;
                tap.itdLms = itdL;
                tap.itdRms = itdR;

                candidates.push_back ({ tap, mag * mag });
            }
        }
    }

    // Prioritize acoustically strongest reflections (so prominent late backwall slaps
    // and strong 1st/2nd-order walls survive!), while rejecting exact duplicate arrival times.
    std::sort (candidates.begin(), candidates.end(),
               [] (const Candidate& a, const Candidate& b) { return a.energy > b.energy; });

    std::vector<EarlyTapSpec> selected;
    selected.reserve (ERPattern::kTapsPerChannel);

    for (const auto& c : candidates)
    {
        if (selected.size() >= ERPattern::kTapsPerChannel)
            break;

        bool tooClose = false;
        for (const auto& existing : selected)
        {
            if (std::abs (existing.timeMs - c.tap.timeMs) < 0.45f)
            {
                tooClose = true;
                break;
            }
        }
        if (! tooClose)
            selected.push_back (c.tap);
    }

    // Sort selected 21 taps chronologically so reflection clusters & gaps are clear
    std::sort (selected.begin(), selected.end(),
               [] (const EarlyTapSpec& a, const EarlyTapSpec& b) { return a.timeMs < b.timeMs; });

    std::array<EarlyTapSpec, ERPattern::kTapsPerChannel> result {};
    for (size_t i = 0; i < selected.size(); ++i)
        result[i] = selected[i];

    return result;
}

inline ERPattern buildPatternFromGeometry (const RoomGeometrySpec& room)
{
    ERPattern pat;
    pat.ipsiCutoffHz   = room.ipsiCutoffHz;
    pat.contraCutoffHz = room.contraCutoffHz;

    const float cx = 0.5f * room.widthM;

    // Left source at (cx - srcOffsetX, srcY, srcZ)
    const float sxL = std::clamp (cx - room.srcOffsetX, 0.35f, room.widthM - 0.35f);
    const float rxL = std::clamp (cx + room.listX,      0.40f, room.widthM - 0.40f);
    pat.tapsL = generateImageSourceTaps (room, sxL, room.srcY, room.srcZ,
                                         rxL, room.listY, room.listZ);

    // Right source mirrored across room width, with subtle physical asymmetry (+14cm Y, +7cm Z)
    // so center-panned mono inputs produce 42 distinct arrivals without comb-filtering.
    const float sxR = std::clamp (cx + room.srcOffsetX, 0.35f, room.widthM - 0.35f);
    const float rxR = std::clamp (cx - room.listX,      0.40f, room.widthM - 0.40f);
    const float syR = std::clamp (room.srcY + 0.14f,    0.35f, room.depthM - 0.35f);
    const float szR = std::clamp (room.srcZ + 0.07f,    0.35f, room.heightM - 0.35f);
    pat.tapsR = generateImageSourceTaps (room, sxR, syR, szR,
                                         rxR, room.listY, room.listZ);

    // Calibrate energy across all 12 room geometries to consistent broadband RMS
    double sumEnergy = 0.0;
    for (size_t i = 0; i < ERPattern::kTapsPerChannel; ++i)
    {
        sumEnergy += static_cast<double> (pat.tapsL[i].gainL) * pat.tapsL[i].gainL
                   + static_cast<double> (pat.tapsL[i].gainR) * pat.tapsL[i].gainR
                   + static_cast<double> (pat.tapsR[i].gainL) * pat.tapsR[i].gainL
                   + static_cast<double> (pat.tapsR[i].gainR) * pat.tapsR[i].gainR;
    }
    const double avgPerChannelEnergy = std::max (0.05, 0.5 * sumEnergy);
    pat.normGain = static_cast<float> (0.62 / std::sqrt (avgPerChannelEnergy));
    return pat;
}

} // namespace detail

/**
 * True-Stereo 4-Path Early Reflections Engine (L->L, L->R, R->L, R->R).
 *
 * Uses Allen & Berkley 3D Image-Source synthesis to generate 21 non-uniform,
 * physically clustered reflections per stereo input channel (42 total) across
 * 12 distinct architectural room geometries, with click-free 25 ms crossfading
 * and SIMD block-vectorized tap accumulation.
 */
class TrueStereoEarlyReflections
{
public:
    static constexpr size_t kTapsPerChannel = ERPattern::kTapsPerChannel;
    static constexpr size_t kNumShapes = static_cast<size_t> (ERShape::Count);
    static constexpr int kMaxBlockSize = 64;

    static const ERPattern& getPattern (ERShape shape) noexcept
    {
        static const std::array<ERPattern, kNumShapes> kPatterns = []
        {
            // { W, D, H,  srcOffsetX, srcY, srcZ,  listX, listY, listZ,
            //   rSide, rFront, rBack, rFloor, rCeiling,  ipsiHz, contraHz }
            static constexpr std::array<RoomGeometrySpec, kNumShapes> kRooms = {{
                // 0: Close Booth (3.4 x 4.0 x 2.4 m) — intimate dry vocal/iso booth
                {  3.4f,  4.0f,  2.4f,  0.55f, 1.10f, 1.50f,  0.12f, 2.25f, 1.55f,
                   0.62f, 0.58f, 0.54f, 0.65f, 0.56f,  9400.0f, 4200.0f },

                // 1: Tiled Room (2.6 x 3.2 x 2.8 m) — tiny bright tile/stairwell reflections
                {  2.6f,  3.2f,  2.8f,  0.48f, 0.85f, 1.45f,  0.14f, 2.05f, 1.60f,
                   0.94f, 0.92f, 0.94f, 0.95f, 0.92f, 16200.0f, 8800.0f },

                // 2: Studio Room (7.4 x 9.2 x 3.5 m) — classic wood recording room
                {  7.4f,  9.2f,  3.5f,  1.25f, 2.30f, 1.45f,  0.20f, 5.20f, 1.60f,
                   0.78f, 0.72f, 0.74f, 0.80f, 0.70f, 11800.0f, 5400.0f },

                // 3: Jazz Club (11.0 x 13.5 x 2.7 m) — low ceiling, warm damped audience rear
                { 11.0f, 13.5f,  2.7f,  1.80f, 2.10f, 1.35f,  0.25f, 5.80f, 1.30f,
                   0.72f, 0.76f, 0.36f, 0.84f, 0.80f,  9800.0f, 4400.0f },

                // 4: Echo Chamber (4.1 x 11.8 x 4.9 m) — narrow, tall hard plaster chamber
                {  4.1f, 11.8f,  4.9f,  0.75f, 2.20f, 1.65f,  0.38f, 6.40f, 1.90f,
                   0.89f, 0.86f, 0.90f, 0.88f, 0.86f, 14500.0f, 7600.0f },

                // 5: Wide Stage (18.0 x 10.5 x 6.5 m) — very wide stage, distant side walls
                { 18.0f, 10.5f,  6.5f,  3.20f, 2.60f, 1.60f,  0.25f, 6.10f, 1.75f,
                   0.84f, 0.74f, 0.68f, 0.82f, 0.72f, 13200.0f, 6200.0f },

                // 6: Scoring Stage (19.0 x 26.0 x 11.5 m) — large film hall, closer Decca-tree mic
                { 19.0f, 26.0f, 11.5f,  3.10f, 4.20f, 1.80f,  0.22f, 8.80f, 2.80f,
                   0.84f, 0.80f, 0.76f, 0.86f, 0.82f, 12800.0f, 6000.0f },

                // 7: Shoebox Hall (14.5 x 28.0 x 12.5 m) — Musikverein concert hall proportions
                { 14.5f, 28.0f, 12.5f,  2.80f, 4.80f, 2.20f,  0.30f, 14.2f, 2.40f,
                   0.88f, 0.78f, 0.82f, 0.76f, 0.84f, 11200.0f, 5000.0f },

                // 8: Cathedral Nave (16.5 x 38.0 x 22.0 m) — deep tall vaulted stone nave
                { 16.5f, 38.0f, 22.0f,  2.60f, 5.50f, 2.40f,  0.35f, 17.5f, 1.90f,
                   0.86f, 0.80f, 0.85f, 0.82f, 0.88f,  8800.0f, 3700.0f },

                // 9: Backwall Slap (11.0 x 19.5 x 5.2 m) — close listener + hard rear wall
                { 11.0f, 19.5f,  5.2f,  1.60f, 2.40f, 1.55f,  0.18f, 4.20f, 1.60f,
                   0.48f, 0.44f, 0.96f, 0.56f, 0.52f, 12600.0f, 5800.0f },

                // 10: Concrete Garage (9.5 x 34.0 x 2.9 m) — low hard concrete ceiling & deep walls
                {  9.5f, 34.0f,  2.9f,  1.50f, 4.50f, 1.50f,  0.30f, 11.2f, 1.65f,
                   0.90f, 0.88f, 0.92f, 0.95f, 0.94f, 13800.0f, 6800.0f },

                // 11: Open Courtyard (22.0 x 26.0 x 30.0 m, NO CEILING) — outdoor stone walls + floor
                { 22.0f, 26.0f, 30.0f,  2.40f, 6.00f, 1.65f,  0.35f, 12.8f, 1.65f,
                   0.88f, 0.84f, 0.86f, 0.82f, 0.00f, 11600.0f, 5400.0f }
            }};

            std::array<ERPattern, kNumShapes> built {};
            for (size_t i = 0; i < kNumShapes; ++i)
                built[i] = detail::buildPatternFromGeometry (kRooms[i]);
            return built;
        }();

        const auto idx = static_cast<size_t> (
            std::clamp (static_cast<int> (shape), 0, static_cast<int> (kNumShapes) - 1));
        return kPatterns[idx];
    }

    void prepare (double sampleRate, float maxSizeScale = 2.6f)
    {
        sampleRate_ = sampleRate;
        msToSamples_ = static_cast<float> (sampleRate * 0.001);

        // Headroom up to 160 ms * maxSizeScale + ITD + block headroom (~425 ms)
        const float maxTimeMs = (160.0f * maxSizeScale) + 4.0f;
        const auto maxSamples = static_cast<size_t> (std::ceil (maxTimeMs * msToSamples_))
                              + static_cast<size_t> (kMaxBlockSize) + 32;

        delayL_.prepare (maxSamples);
        delayR_.prepare (maxSamples);

        xfadeInc_ = static_cast<float> (1.0 / std::max (1.0, 0.025 * sampleRate)); // 25 ms crossfade

        // Ensure patterns are built during prepare (never lazily on audio thread)
        for (size_t i = 0; i < kNumShapes; ++i)
            (void) getPattern (static_cast<ERShape> (i));

        activeShape_   = ERShape::StudioRoom;
        prevShape_     = ERShape::StudioRoom;
        activePattern_ = &getPattern (activeShape_);
        prevPattern_   = activePattern_;
        xfadePos_      = 1.0f;

        activeCache_.cachedSize = -1.0f;
        prevCache_.cachedSize   = -1.0f;
        applyFilterCutoffs (*activePattern_);
        reset();
    }

    void reset() noexcept
    {
        delayL_.reset();
        delayR_.reset();
        ipsiFilterL_.reset();
        ipsiFilterR_.reset();
        contraFilterLtoR_.reset();
        contraFilterRtoL_.reset();
    }

    void setShape (ERShape newShape, bool snapImmediately = false) noexcept
    {
        const auto clamped = static_cast<ERShape> (
            std::clamp (static_cast<int> (newShape), 0, static_cast<int> (kNumShapes) - 1));

        if (clamped == activeShape_)
            return;

        if (snapImmediately)
        {
            prevShape_     = clamped;
            activeShape_   = clamped;
            activePattern_ = &getPattern (activeShape_);
            prevPattern_   = activePattern_;
            xfadePos_      = 1.0f;
            activeCache_.cachedSize = -1.0f;
            prevCache_.cachedSize   = -1.0f;
        }
        else
        {
            prevShape_     = activeShape_;
            prevPattern_   = activePattern_;
            prevCache_     = activeCache_;
            activeShape_   = clamped;
            activePattern_ = &getPattern (activeShape_);
            xfadePos_      = 0.0f;
            activeCache_.cachedSize = -1.0f;
        }
        applyFilterCutoffs (*activePattern_);
    }

    /**
     * Processes one True-Stereo sample pair into `outL`, `outR`.
     * Retained for single-sample callers / unit tests.
     */
    inline void processSample (float inL, float inR,
                               float sizeScale,
                               float crossfeedNorm,
                               float& outL, float& outR) noexcept
    {
        delayL_.push (inL);
        delayR_.push (inR);

        const float size = std::clamp (sizeScale, 0.25f, 2.55f);
        const float contraScale = 0.55f + 0.60f * std::clamp (crossfeedNorm, 0.0f, 1.0f);

        ensureCache (activeCache_, *activePattern_, size);

        float sumLL = 0.0f, sumLR = 0.0f, sumRR = 0.0f, sumRL = 0.0f;
        accumulateSampleCached (activeCache_, sumLL, sumLR, sumRR, sumRL);

        if (xfadePos_ < 1.0f)
        {
            ensureCache (prevCache_, *prevPattern_, size);
            float prevLL = 0.0f, prevLR = 0.0f, prevRR = 0.0f, prevRL = 0.0f;
            accumulateSampleCached (prevCache_, prevLL, prevLR, prevRR, prevRL);

            const float wNew = xfadePos_;
            const float wOld = 1.0f - wNew;
            sumLL = wOld * prevLL + wNew * sumLL;
            sumLR = wOld * prevLR + wNew * sumLR;
            sumRR = wOld * prevRR + wNew * sumRR;
            sumRL = wOld * prevRL + wNew * sumRL;

            xfadePos_ = std::min (1.0f, xfadePos_ + xfadeInc_);
        }

        const float ll = ipsiFilterL_.process (sumLL);
        const float rr = ipsiFilterR_.process (sumRR);
        const float lr = contraFilterLtoR_.process (sumLR * contraScale);
        const float rl = contraFilterRtoL_.process (sumRL * contraScale);

        outL = ll + rl;
        outR = rr + lr;
    }

    /**
     * High-throughput SIMD block processor (numSamples <= kMaxBlockSize).
     *
     * Because the ER engine is purely feedforward (FIR), pushing all `numSamples`
     * into the guard-mirrored ring buffers first allows each of the 42 taps to read
     * sequentially in linear memory, turning 84 scalar reads/sample into SIMD FMAs.
     */
    inline void processBlock (const float* __restrict inL,
                              const float* __restrict inR,
                              float* __restrict outL,
                              float* __restrict outR,
                              int numSamples,
                              float sizeScale,
                              float crossfeedNorm) noexcept
    {
        const float size = std::clamp (sizeScale, 0.25f, 2.55f);
        const float contraScale = 0.55f + 0.60f * std::clamp (crossfeedNorm, 0.0f, 1.0f);

        const size_t wBeforeL = delayL_.writeIndex();
        const size_t wBeforeR = delayR_.writeIndex();
        delayL_.pushBlock (inL, numSamples);
        delayR_.pushBlock (inR, numSamples);

        ensureCache (activeCache_, *activePattern_, size);

        alignas(32) float sumLL[kMaxBlockSize];
        alignas(32) float sumLR[kMaxBlockSize];
        alignas(32) float sumRL[kMaxBlockSize];
        alignas(32) float sumRR[kMaxBlockSize];

        accumulateBlockCached (activeCache_, wBeforeL, wBeforeR, numSamples,
                               sumLL, sumLR, sumRL, sumRR);

        if (xfadePos_ < 1.0f)
        {
            ensureCache (prevCache_, *prevPattern_, size);

            alignas(32) float prevLL[kMaxBlockSize];
            alignas(32) float prevLR[kMaxBlockSize];
            alignas(32) float prevRL[kMaxBlockSize];
            alignas(32) float prevRR[kMaxBlockSize];

            accumulateBlockCached (prevCache_, wBeforeL, wBeforeR, numSamples,
                                   prevLL, prevLR, prevRL, prevRR);

            float pos = xfadePos_;
            const float inc = xfadeInc_;
            for (int n = 0; n < numSamples; ++n)
            {
                const float wNew = pos;
                const float wOld = 1.0f - wNew;
                sumLL[n] = wOld * prevLL[n] + wNew * sumLL[n];
                sumLR[n] = wOld * prevLR[n] + wNew * sumLR[n];
                sumRL[n] = wOld * prevRL[n] + wNew * sumRL[n];
                sumRR[n] = wOld * prevRR[n] + wNew * sumRR[n];
                pos = std::min (1.0f, pos + inc);
            }
            xfadePos_ = pos;
        }

        // Apply 4 one-pole wall/head-shadow absorption filters in registers
        const float cIpsiL = ipsiFilterL_.getCoeff();
        const float cIpsiR = ipsiFilterR_.getCoeff();
        const float cConLR = contraFilterLtoR_.getCoeff();
        const float cConRL = contraFilterRtoL_.getCoeff();

        float sIpsiL = ipsiFilterL_.getState();
        float sIpsiR = ipsiFilterR_.getState();
        float sConLR = contraFilterLtoR_.getState();
        float sConRL = contraFilterRtoL_.getState();

        for (int n = 0; n < numSamples; ++n)
        {
            sIpsiL += cIpsiL * (sumLL[n] - sIpsiL);
            sIpsiR += cIpsiR * (sumRR[n] - sIpsiR);
            sConLR += cConLR * (sumLR[n] * contraScale - sConLR);
            sConRL += cConRL * (sumRL[n] * contraScale - sConRL);

            outL[n] = sIpsiL + sConRL;
            outR[n] = sIpsiR + sConLR;
        }

        ipsiFilterL_.setState (sIpsiL);
        ipsiFilterR_.setState (sIpsiR);
        contraFilterLtoR_.setState (sConLR);
        contraFilterRtoL_.setState (sConRL);
    }

private:
    struct TapCache
    {
        float cachedSize = -1.0f;

        std::array<size_t, kTapsPerChannel> dLL {};
        std::array<size_t, kTapsPerChannel> dLR {};
        std::array<size_t, kTapsPerChannel> dRL {};
        std::array<size_t, kTapsPerChannel> dRR {};

        // Pre-folded weights: w0 = (1 - frac) * gain * normGain, w1 = frac * gain * normGain
        std::array<float, kTapsPerChannel> w0LL {};
        std::array<float, kTapsPerChannel> w1LL {};
        std::array<float, kTapsPerChannel> w0LR {};
        std::array<float, kTapsPerChannel> w1LR {};
        std::array<float, kTapsPerChannel> w0RL {};
        std::array<float, kTapsPerChannel> w1RL {};
        std::array<float, kTapsPerChannel> w0RR {};
        std::array<float, kTapsPerChannel> w1RR {};
    };

    void applyFilterCutoffs (const ERPattern& pat) noexcept
    {
        ipsiFilterL_.setCutoff (sampleRate_, pat.ipsiCutoffHz);
        ipsiFilterR_.setCutoff (sampleRate_, pat.ipsiCutoffHz);
        contraFilterLtoR_.setCutoff (sampleRate_, pat.contraCutoffHz);
        contraFilterRtoL_.setCutoff (sampleRate_, pat.contraCutoffHz);
    }

    inline void ensureCache (TapCache& cache, const ERPattern& pat, float size) const noexcept
    {
        if (std::abs (size - cache.cachedSize) <= 1.0e-5f)
            return;

        cache.cachedSize = size;
        const float maxD = std::min (delayL_.getMaxDelay(), delayR_.getMaxDelay());
        const float norm = pat.normGain;

        auto fillTap = [this, maxD, norm] (float delayMs, float gain,
                                           size_t& dOut, float& w0Out, float& w1Out) noexcept
        {
            const float clamped = std::clamp (delayMs * msToSamples_, 1.0f, maxD);
            const auto dInt = static_cast<size_t> (clamped);
            const float frac = clamped - static_cast<float> (dInt);
            const float g = gain * norm;
            dOut  = dInt;
            w0Out = (1.0f - frac) * g;
            w1Out = frac * g;
        };

        for (size_t i = 0; i < kTapsPerChannel; ++i)
        {
            const auto& tL = pat.tapsL[i];
            const float baseL = tL.timeMs * size;
            fillTap (baseL + tL.itdLms, tL.gainL, cache.dLL[i], cache.w0LL[i], cache.w1LL[i]);
            fillTap (baseL + tL.itdRms, tL.gainR, cache.dLR[i], cache.w0LR[i], cache.w1LR[i]);

            const auto& tR = pat.tapsR[i];
            const float baseR = tR.timeMs * size;
            fillTap (baseR + tR.itdLms, tR.gainL, cache.dRL[i], cache.w0RL[i], cache.w1RL[i]);
            fillTap (baseR + tR.itdRms, tR.gainR, cache.dRR[i], cache.w0RR[i], cache.w1RR[i]);
        }
    }

    inline void accumulateSampleCached (const TapCache& c,
                                        float& outLL, float& outLR,
                                        float& outRR, float& outRL) const noexcept
    {
        const float* pL = delayL_.data();
        const float* pR = delayR_.data();
        const size_t mL = delayL_.mask();
        const size_t mR = delayR_.mask();
        const size_t wL = delayL_.writeIndex();
        const size_t wR = delayR_.writeIndex();

        float sLL = 0.0f, sLR = 0.0f, sRL = 0.0f, sRR = 0.0f;
        for (size_t i = 0; i < kTapsPerChannel; ++i)
        {
            const auto iLL = static_cast<ptrdiff_t> ((wL - c.dLL[i]) & mL);
            sLL += pL[iLL] * c.w0LL[i] + pL[iLL - 1] * c.w1LL[i];

            const auto iLR = static_cast<ptrdiff_t> ((wL - c.dLR[i]) & mL);
            sLR += pL[iLR] * c.w0LR[i] + pL[iLR - 1] * c.w1LR[i];

            const auto iRL = static_cast<ptrdiff_t> ((wR - c.dRL[i]) & mR);
            sRL += pR[iRL] * c.w0RL[i] + pR[iRL - 1] * c.w1RL[i];

            const auto iRR = static_cast<ptrdiff_t> ((wR - c.dRR[i]) & mR);
            sRR += pR[iRR] * c.w0RR[i] + pR[iRR - 1] * c.w1RR[i];
        }

        outLL = sLL;
        outLR = sLR;
        outRR = sRR;
        outRL = sRL;
    }

    static inline void accumTapLine (const float* __restrict buf,
                                     size_t bufSize,
                                     size_t startIdx,
                                     int numSamples,
                                     float w0,
                                     float w1,
                                     float* __restrict dst) noexcept
    {
        const size_t count = static_cast<size_t> (numSamples);
        if (startIdx + count <= bufSize)
        {
            const float* __restrict src = buf + startIdx;
            for (int n = 0; n < numSamples; ++n)
                dst[n] += src[n] * w0 + src[n - 1] * w1;
        }
        else
        {
            const int first = static_cast<int> (bufSize - startIdx);
            const float* __restrict srcA = buf + startIdx;
            for (int n = 0; n < first; ++n)
                dst[n] += srcA[n] * w0 + srcA[n - 1] * w1;

            const int rem = numSamples - first;
            float* __restrict dstB = dst + first;
            // buf[-1] is the mirrored copy of buf[bufSize - 1] via DelayLine guard zone!
            for (int n = 0; n < rem; ++n)
                dstB[n] += buf[n] * w0 + buf[n - 1] * w1;
        }
    }

    inline void accumulateBlockCached (const TapCache& c,
                                       size_t wBeforeL,
                                       size_t wBeforeR,
                                       int numSamples,
                                       float* __restrict outLL,
                                       float* __restrict outLR,
                                       float* __restrict outRL,
                                       float* __restrict outRR) const noexcept
    {
        for (int n = 0; n < numSamples; ++n)
        {
            outLL[n] = 0.0f;
            outLR[n] = 0.0f;
            outRL[n] = 0.0f;
            outRR[n] = 0.0f;
        }

        const float* pL = delayL_.data();
        const float* pR = delayR_.data();
        const size_t szL = delayL_.size();
        const size_t szR = delayR_.size();
        const size_t mL  = delayL_.mask();
        const size_t mR  = delayR_.mask();
        const size_t wRefL = wBeforeL + 1;
        const size_t wRefR = wBeforeR + 1;

        for (size_t i = 0; i < kTapsPerChannel; ++i)
        {
            accumTapLine (pL, szL, (wRefL - c.dLL[i]) & mL, numSamples, c.w0LL[i], c.w1LL[i], outLL);
            accumTapLine (pL, szL, (wRefL - c.dLR[i]) & mL, numSamples, c.w0LR[i], c.w1LR[i], outLR);
            accumTapLine (pR, szR, (wRefR - c.dRL[i]) & mR, numSamples, c.w0RL[i], c.w1RL[i], outRL);
            accumTapLine (pR, szR, (wRefR - c.dRR[i]) & mR, numSamples, c.w0RR[i], c.w1RR[i], outRR);
        }
    }

    double sampleRate_ = 48000.0;
    float msToSamples_ = 48.0f;

    ERShape activeShape_ = ERShape::StudioRoom;
    ERShape prevShape_   = ERShape::StudioRoom;
    const ERPattern* activePattern_ = nullptr;
    const ERPattern* prevPattern_   = nullptr;
    float xfadePos_ = 1.0f;
    float xfadeInc_ = 0.001f;

    mutable TapCache activeCache_;
    mutable TapCache prevCache_;

    DelayLine delayL_;
    DelayLine delayR_;

    OnePoleLowPass ipsiFilterL_;
    OnePoleLowPass ipsiFilterR_;
    OnePoleLowPass contraFilterLtoR_;
    OnePoleLowPass contraFilterRtoL_;
};

} // namespace roomhhn16::dsp
