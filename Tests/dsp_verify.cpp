#include "../Source/DSP/RoomHHN16Engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

using namespace roomhhn16::dsp;

namespace
{

// Simple 2nd-order constant-skirt bandpass biquad for octave-band RT60 measurement
struct BandpassFilter
{
    double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void configure (double fs, double f0, double Q)
    {
        const double w0 = 2.0 * kPi * f0 / fs;
        const double alpha = std::sin (w0) / (2.0 * Q);
        const double a0 = 1.0 + alpha;
        b0 = alpha / a0;
        b1 = 0.0;
        b2 = -alpha / a0;
        a1 = (-2.0 * std::cos (w0)) / a0;
        a2 = (1.0 - alpha) / a0;
        reset();
    }

    void reset() { z1 = z2 = 0.0; }

    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Apply 4th-order bandpass (2 cascaded biquads) to a mono IR
std::vector<double> filterBand (const std::vector<float>& ir, double fs, double centerHz, double Q = 1.414)
{
    BandpassFilter f1, f2;
    f1.configure (fs, centerHz, Q);
    f2.configure (fs, centerHz, Q);

    std::vector<double> out (ir.size());
    for (size_t i = 0; i < ir.size(); ++i)
        out[i] = f2.process (f1.process (static_cast<double> (ir[i])));
    return out;
}

// Compute Schroeder T30-extrapolated RT60 (fit from -5 dB to -35 dB)
double measureSchroederRT60 (const std::vector<double>& signal, double fs)
{
    const size_t N = signal.size();
    if (N < 100) return 0.0;

    // Backward cumulative energy integration
    std::vector<double> edc (N, 0.0);
    double acc = 0.0;
    for (size_t i = N; i-- > 0;)
    {
        acc += signal[i] * signal[i];
        edc[i] = acc;
    }

    const double totalEnergy = edc[0];
    if (totalEnergy <= 1.0e-18) return 0.0;

    // Linear regression on dB(t) where dB in [-35, -5]
    double sumT = 0.0, sumY = 0.0, sumTT = 0.0, sumTY = 0.0;
    size_t count = 0;

    for (size_t i = 0; i < N; ++i)
    {
        if (edc[i] <= 1.0e-20) break;
        const double db = 10.0 * std::log10 (edc[i] / totalEnergy);
        if (db <= -5.0 && db >= -35.0)
        {
            const double t = static_cast<double> (i) / fs;
            sumT  += t;
            sumY  += db;
            sumTT += t * t;
            sumTY += t * db;
            ++count;
        }
        else if (db < -35.0)
        {
            break;
        }
    }

    if (count < 20) return 0.0;
    const double n = static_cast<double> (count);
    const double denom = n * sumTT - sumT * sumT;
    if (std::abs (denom) < 1.0e-15) return 0.0;

    const double slope = (n * sumTY - sumT * sumY) / denom; // dB per second (negative)
    if (slope >= -1.0e-6) return 0.0;
    return -60.0 / slope;
}

struct StereoIR
{
    std::vector<float> L;
    std::vector<float> R;
};

StereoIR captureIR (const EngineParameters& params, double fs, double durationSec,
                    float impulseL, float impulseR)
{
    const size_t totalSamples = static_cast<size_t> (std::ceil (durationSec * fs));
    StereoIR ir;
    ir.L.assign (totalSamples, 0.0f);
    ir.R.assign (totalSamples, 0.0f);

    if (totalSamples > 0)
    {
        ir.L[0] = impulseL;
        ir.R[0] = impulseR;
    }

    RoomHHN16Engine engine;
    engine.prepare (fs, 512);
    engine.applyParameters (params, true);

    constexpr int kBlock = 512;
    for (size_t offset = 0; offset < totalSamples; offset += kBlock)
    {
        const int n = static_cast<int> (std::min<size_t> (kBlock, totalSamples - offset));
        engine.processBlock (ir.L.data() + offset, ir.R.data() + offset, n, params);
    }
    return ir;
}

double windowEnergy (const std::vector<float>& x, size_t start, size_t end)
{
    end = std::min (end, x.size());
    double sum = 0.0;
    for (size_t i = start; i < end; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return sum;
}

double measureIACC (const std::vector<float>& L, const std::vector<float>& R,
                    double fs, double startSec, double endSec)
{
    const size_t i0 = static_cast<size_t> (startSec * fs);
    const size_t i1 = std::min (L.size(), static_cast<size_t> (endSec * fs));
    const int maxLag = static_cast<int> (std::round (0.001 * fs)); // +/- 1 ms

    double eL = 0.0, eR = 0.0;
    for (size_t i = i0; i < i1; ++i)
    {
        eL += static_cast<double> (L[i]) * L[i];
        eR += static_cast<double> (R[i]) * R[i];
    }
    const double denom = std::sqrt (eL * eR);
    if (denom <= 1.0e-15) return 0.0;

    double maxCorr = 0.0;
    for (int lag = -maxLag; lag <= maxLag; ++lag)
    {
        double num = 0.0;
        for (size_t i = i0; i < i1; ++i)
        {
            const int j = static_cast<int> (i) + lag;
            if (j >= static_cast<int> (i0) && j < static_cast<int> (i1))
                num += static_cast<double> (L[i]) * R[static_cast<size_t> (j)];
        }
        maxCorr = std::max (maxCorr, std::abs (num) / denom);
    }
    return maxCorr;
}

void writeStereoWav (const std::string& path, const StereoIR& ir, uint32_t sampleRate)
{
    std::ofstream out (path, std::ios::binary);
    if (! out) return;

    const uint32_t numFrames = static_cast<uint32_t> (ir.L.size());
    const uint16_t numChannels = 2;
    const uint16_t bitsPerSample = 16;
    const uint32_t byteRate = sampleRate * numChannels * (bitsPerSample / 8);
    const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
    const uint32_t dataSize = numFrames * blockAlign;
    const uint32_t chunkSize = 36 + dataSize;

    auto writeU32 = [&] (uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); };
    auto writeU16 = [&] (uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); };

    out.write ("RIFF", 4); writeU32 (chunkSize);
    out.write ("WAVE", 4);
    out.write ("fmt ", 4); writeU32 (16); writeU16 (1); writeU16 (numChannels);
    writeU32 (sampleRate); writeU32 (byteRate); writeU16 (blockAlign); writeU16 (bitsPerSample);
    out.write ("data", 4); writeU32 (dataSize);

    float peak = 1.0e-6f;
    for (size_t i = 0; i < ir.L.size(); ++i)
        peak = std::max ({ peak, std::abs (ir.L[i]), std::abs (ir.R[i]) });
    const float norm = 0.89f / peak;

    for (size_t i = 0; i < ir.L.size(); ++i)
    {
        const auto sL = static_cast<int16_t> (std::clamp (ir.L[i] * norm, -1.0f, 1.0f) * 32767.0f);
        const auto sR = static_cast<int16_t> (std::clamp (ir.R[i] * norm, -1.0f, 1.0f) * 32767.0f);
        out.write (reinterpret_cast<const char*> (&sL), 2);
        out.write (reinterpret_cast<const char*> (&sR), 2);
    }
}

} // namespace

int main (int argc, char** argv)
{
    bool dumpWav = false;
    for (int i = 1; i < argc; ++i)
        if (std::string (argv[i]) == "--dump-wav")
            dumpWav = true;

    int failures = 0;
    auto check = [&failures] (bool cond, const std::string& label)
    {
        std::cout << (cond ? "  [PASS] " : "  [FAIL] ") << label << "\n";
        if (! cond) ++failures;
    };

    std::cout << std::fixed << std::setprecision (4);
    std::cout << "=== Room HH-N16 DSP Verification Suite ===\n\n";

    // -------------------------------------------------------------------------
    // 1. Matrix Orthogonality & Self-Reflection Check
    // -------------------------------------------------------------------------
    std::cout << "[1] N=16 Permuted Householder + Givens Matrix Orthogonality\n";
    for (float cf : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        constexpr size_t N = HouseholderFDN::kNumLines;
        std::array<std::array<double, N>, N> A {};
        for (size_t col = 0; col < N; ++col)
        {
            std::array<float, N> e {};
            e[col] = 1.0f;
            std::array<float, N> out {};
            HouseholderFDN::applyFeedbackMatrix (e, out, cf);
            for (size_t row = 0; row < N; ++row)
                A[row][col] = static_cast<double> (out[row]);
        }

        double frobErr2 = 0.0;
        double maxDiag = 0.0;
        for (size_t i = 0; i < N; ++i)
        {
            maxDiag = std::max (maxDiag, std::abs (A[i][i]));
            for (size_t j = 0; j < N; ++j)
            {
                double dot = 0.0;
                for (size_t k = 0; k < N; ++k)
                    dot += A[k][i] * A[k][j];
                const double target = (i == j) ? 1.0 : 0.0;
                const double diff = dot - target;
                frobErr2 += diff * diff;
            }
        }
        const double frobErr = std::sqrt (frobErr2);
        std::cout << "    crossfeed=" << cf << "  ||A^T A - I||_F=" << frobErr
                  << "  max|diag|=" << maxDiag << "\n";
        check (frobErr < 1.0e-5, "Orthogonality error < 1e-5");
        check (maxDiag < 0.25, "No 0.875 self-reflection on diagonal");
    }

    // -------------------------------------------------------------------------
    // 2. Jot Absorption Filter Passivity & Frequency Response
    // -------------------------------------------------------------------------
    std::cout << "\n[2] Jot Absorption Filter Passivity & Theoretical RT60(f)\n";
    {
        JotAbsorptionFilter filt;
        const double fs = 48000.0;
        const double delaySec = 0.050;
        filt.configure (fs, delaySec, 2.0, 1.5, 250.0, 0.35, 4500.0);

        double maxMag = 0.0;
        for (int k = 0; k <= 200; ++k)
        {
            const double freq = 10.0 * std::pow (2000.0, static_cast<double> (k) / 200.0);
            if (freq >= fs * 0.499) break;
            maxMag = std::max (maxMag, filt.magnitudeAt (freq, fs));
        }

        const double rtLow  = JotAbsorptionFilter::computeTheoreticalRT60 (40.0, fs, 2.0, 1.5, 250.0, 0.35, 4500.0);
        const double rtMid  = JotAbsorptionFilter::computeTheoreticalRT60 (1000.0, fs, 2.0, 1.5, 250.0, 0.35, 4500.0);
        const double rtHigh = JotAbsorptionFilter::computeTheoreticalRT60 (18000.0, fs, 2.0, 1.5, 250.0, 0.35, 4500.0);
        std::cout << "    max|H|=" << maxMag << "  RT60(40Hz)=" << rtLow
                  << "s  RT60(1kHz)=" << rtMid << "s  RT60(18kHz)=" << rtHigh << "s\n";
        check (maxMag < 1.0, "Filter strictly passive across full spectrum");
        check (std::abs (rtLow - 3.0) < 0.25, "Low RT60 matches ~3.0s target");
        check (std::abs (rtMid - 2.0) < 0.15, "Mid RT60 matches ~2.0s target");
        check (std::abs (rtHigh - 0.70) < 0.15, "High RT60 matches ~0.70s target");
    }

    // -------------------------------------------------------------------------
    // 3. True-Stereo 4-Path Impulse Responses (h_LL, h_LR, h_RL, h_RR)
    // -------------------------------------------------------------------------
    std::cout << "\n[3] True-Stereo 4-Path Localization & Cross-Feed Progression\n";
    {
        const double fs = 48000.0;
        EngineParameters p;
        p.roomSizeMeters = 18.0f;
        p.preDelayMs = 0.0f;
        p.mix = 1.0f;
        p.erLevel = 0.45f;
        p.decaySec = 1.8f;
        p.crossfeed = 0.15f;
        p.highCutHz = 20000.0f;
        p.modDepth = 0.0f; // deterministic for exact symmetry check

        auto irL = captureIR (p, fs, 2.0, 1.0f, 0.0f);
        auto irR = captureIR (p, fs, 2.0, 0.0f, 1.0f);
        auto irC = captureIR (p, fs, 2.0, 0.7071f, 0.7071f);

        const size_t earlyEnd = static_cast<size_t> (0.070 * fs);
        const size_t lateStart = static_cast<size_t> (0.150 * fs);
        const size_t lateEnd   = static_cast<size_t> (1.200 * fs);

        const double eLL_early = windowEnergy (irL.L, 0, earlyEnd);
        const double eLR_early = windowEnergy (irL.R, 0, earlyEnd);
        const double eRR_early = windowEnergy (irR.R, 0, earlyEnd);
        const double eRL_early = windowEnergy (irR.L, 0, earlyEnd);

        const double earlySepL_dB = 10.0 * std::log10 ((eLL_early + 1e-12) / (eLR_early + 1e-12));
        const double earlySepR_dB = 10.0 * std::log10 ((eRR_early + 1e-12) / (eRL_early + 1e-12));

        const double eC_L = windowEnergy (irC.L, 0, irC.L.size());
        const double eC_R = windowEnergy (irC.R, 0, irC.R.size());
        const double centerImbalance_dB = 10.0 * std::log10 ((eC_L + 1e-12) / (eC_R + 1e-12));

        // Compare late L->R energy at low vs high crossfeed
        const double eLL_late_lowCF = windowEnergy (irL.L, lateStart, lateEnd);
        const double eLR_late_lowCF = windowEnergy (irL.R, lateStart, lateEnd);
        const double ratioLowCF = eLR_late_lowCF / (eLL_late_lowCF + 1e-12);

        EngineParameters pHighCF = p;
        pHighCF.crossfeed = 0.95f;
        auto irL_highCF = captureIR (pHighCF, fs, 2.0, 1.0f, 0.0f);
        const double eLL_late_highCF = windowEnergy (irL_highCF.L, lateStart, lateEnd);
        const double eLR_late_highCF = windowEnergy (irL_highCF.R, lateStart, lateEnd);
        const double ratioHighCF = eLR_late_highCF / (eLL_late_highCF + 1e-12);

        std::cout << "    Early sep L->L vs L->R: +" << earlySepL_dB << " dB\n";
        std::cout << "    Early sep R->R vs R->L: +" << earlySepR_dB << " dB\n";
        std::cout << "    Center-input L/R balance: " << centerImbalance_dB << " dB\n";
        std::cout << "    Late L->R / L->L energy ratio: lowCF=" << ratioLowCF
                  << "  highCF=" << ratioHighCF << "\n";

        check (earlySepL_dB > 3.0, "Left source localized strongly left in early field (> +3 dB)");
        check (earlySepR_dB > 3.0, "Right source localized strongly right in early field (> +3 dB)");
        check (std::abs (centerImbalance_dB) < 0.6, "Center mono input maintains L/R energy balance (< 0.6 dB)");
        check (ratioHighCF > ratioLowCF * 1.15 && ratioHighCF > 0.70,
               "Higher Crossfeed noticeably increases late L->R diffuse bloom");

        if (dumpWav)
        {
            writeStereoWav ("ir_left_source.wav", irL, 48000);
            writeStereoWav ("ir_right_source.wav", irR, 48000);
            writeStereoWav ("ir_center_source.wav", irC, 48000);
            std::cout << "    [INFO] Exported ir_left_source.wav, ir_right_source.wav, ir_center_source.wav\n";
        }
    }

    // -------------------------------------------------------------------------
    // 4. Multi-Band Schroeder RT60 Accuracy Across Sample Rates
    // -------------------------------------------------------------------------
    std::cout << "\n[4] Multi-Band Schroeder RT60(f) Accuracy & Sample-Rate Invariance\n";
    {
        // Test A: Flat RT60 = 2.2s across 44.1 / 48 / 96 kHz
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            EngineParameters p;
            p.roomSizeMeters = 18.0f;
            p.mix = 1.0f;
            p.preDelayMs = 0.0f;
            p.erLevel = 1.0f; // 100% Late Only: isolate pure FDN decay
            p.decaySec = 2.2f;
            p.lowDecayMult = 1.0f;
            p.highDecayMult = 1.0f;
            p.lowCutHz = 20.0f;
            p.highCutHz = 20000.0f;
            p.modDepth = 0.25f;

            auto ir = captureIR (p, fs, 3.8, 1.0f, 1.0f);
            const double rtLow  = measureSchroederRT60 (filterBand (ir.L, fs, 160.0), fs);
            const double rtMid  = measureSchroederRT60 (filterBand (ir.L, fs, 1000.0), fs);
            const double rtHigh = measureSchroederRT60 (filterBand (ir.L, fs, 6000.0), fs);

            std::cout << "    Flat 2.2s @ " << static_cast<int> (fs) << " Hz: "
                      << "Low(160Hz)=" << rtLow << "s  Mid(1kHz)=" << rtMid
                      << "s  High(6kHz)=" << rtHigh << "s\n";

            check (std::abs (rtMid - 2.2) < 0.25, "Flat Mid RT60 within +/-0.25s @ " + std::to_string (static_cast<int> (fs)) + "Hz");
            check (std::abs (rtLow - 2.2) < 0.30, "Flat Low RT60 within +/-0.30s @ " + std::to_string (static_cast<int> (fs)) + "Hz");
            check (std::abs (rtHigh - 2.2) < 0.30, "Flat High RT60 within +/-0.30s @ " + std::to_string (static_cast<int> (fs)) + "Hz");
        }

        // Test B: Shaped RT60(f): warm bass (1.4x), damped highs (0.35x)
        {
            const double fs = 48000.0;
            EngineParameters p;
            p.roomSizeMeters = 18.0f;
            p.mix = 1.0f;
            p.preDelayMs = 0.0f;
            p.erLevel = 1.0f; // 100% Late Only
            p.decaySec = 2.0f;
            p.lowDecayMult = 1.45f;
            p.lowXoverHz = 280.0f;
            p.highDecayMult = 0.35f;
            p.highXoverHz = 3500.0f;
            p.lowCutHz = 20.0f;
            p.highCutHz = 20000.0f;

            auto ir = captureIR (p, fs, 4.5, 1.0f, 1.0f);
            const double rtLow  = measureSchroederRT60 (filterBand (ir.L, fs, 120.0), fs);
            const double rtMid  = measureSchroederRT60 (filterBand (ir.L, fs, 1000.0), fs);
            const double rtHigh = measureSchroederRT60 (filterBand (ir.L, fs, 8000.0), fs);

            std::cout << "    Shaped (L=1.45x, M=2.0s, H=0.35x): "
                      << "Low(120Hz)=" << rtLow << "s  Mid(1kHz)=" << rtMid
                      << "s  High(8kHz)=" << rtHigh << "s\n";

            check (rtLow > rtMid * 1.15, "Warm bass decays noticeably slower than mid");
            check (std::abs (rtMid - 2.0) < 0.30, "Mid RT60 tracks 2.0s target");
            check (rtHigh < rtMid * 0.65, "Damped treble decays noticeably faster than mid");
        }
    }

    // -------------------------------------------------------------------------
    // 5. Late-Tail Stereo Decorrelation (IACC)
    // -------------------------------------------------------------------------
    std::cout << "\n[5] Late-Tail Stereo Decorrelation (IACC)\n";
    {
        const double fs = 48000.0;
        EngineParameters p;
        p.mix = 1.0f;
        p.decaySec = 2.4f;
        p.crossfeed = 0.45f;
        p.width = 1.0f;

        auto ir = captureIR (p, fs, 2.5, 1.0f, 1.0f); // identical mono input L == R
        const double iacc = measureIACC (ir.L, ir.R, fs, 0.10, 1.50);
        std::cout << "    Mono-fed diffuse tail IACC (100ms..1500ms) = " << iacc << "\n";
        check (iacc < 0.35, "Diffuse tail is well decorrelated (IACC < 0.35)");
    }

    // -------------------------------------------------------------------------
    // 6. Extreme Parameter Sweep, Stability & NaN/Inf Safety
    // -------------------------------------------------------------------------
    std::cout << "\n[6] Extreme Automation Sweep & Stability Safety\n";
    {
        const double fs = 48000.0;
        RoomHHN16Engine engine;
        engine.prepare (fs, 256);

        bool allFinite = true;
        float maxPeak = 0.0f;

        std::vector<float> bufL (256), bufR (256);
        uint32_t rng = 0x12345678u;
        auto nextNoise = [&rng]() -> float
        {
            rng = rng * 1664525u + 1013904223u;
            return (static_cast<float> (rng & 0xFFFFu) / 32768.0f) - 1.0f;
        };

        // 4 seconds of active signal + rapid parameter sweeps across full ranges
        const int numBlocks = static_cast<int> ((4.0 * fs) / 256.0);
        for (int b = 0; b < numBlocks; ++b)
        {
            const float phase = static_cast<float> (b) / static_cast<float> (numBlocks);
            EngineParameters p;
            p.roomSizeMeters = 5.0f + 40.0f * (0.5f + 0.5f * std::sin (phase * 17.0f));
            p.preDelayMs     = 250.0f * (0.5f + 0.5f * std::cos (phase * 11.0f));
            p.decaySec       = 0.20f + 69.80f * (0.5f + 0.5f * std::sin (phase * 7.0f));
            p.lowDecayMult   = 0.25f + 1.75f * (0.5f + 0.5f * std::cos (phase * 13.0f));
            p.lowXoverHz     = 80.0f + 720.0f * phase;
            p.highDecayMult  = 0.10f + 0.90f * (1.0f - phase);
            p.highXoverHz    = 1500.0f + 10500.0f * phase;
            p.lowCutHz       = 20.0f + 480.0f * phase;
            p.highCutHz      = 1500.0f + 18500.0f * (1.0f - phase);
            p.diffusion      = phase;
            p.modRateHz      = 0.05f + 1.95f * phase;
            p.modDepth       = 1.0f;
            p.erShape        = static_cast<ERShape> (b % static_cast<int> (ERShape::Count));
            p.crossfeed      = phase;
            p.width          = 1.50f * phase;
            p.erLevel        = 1.0f;
            p.mix            = 1.0f;

            for (int n = 0; n < 256; ++n)
            {
                const float env = (b < numBlocks / 2) ? 0.25f : 0.0f;
                bufL[n] = nextNoise() * env;
                bufR[n] = nextNoise() * env;
            }

            engine.processBlock (bufL.data(), bufR.data(), 256, p);

            for (int n = 0; n < 256; ++n)
            {
                if (! std::isfinite (bufL[n]) || ! std::isfinite (bufR[n]))
                    allFinite = false;
                maxPeak = std::max ({ maxPeak, std::abs (bufL[n]), std::abs (bufR[n]) });
            }
        }

        std::cout << "    All finite: " << (allFinite ? "yes" : "NO")
                  << "  maxPeak=" << maxPeak << "\n";
        check (allFinite, "Zero NaNs or Infs under extreme automation sweeps");
        check (maxPeak < 6.0f, "Output stays bounded without blow-up");
    }

    // -------------------------------------------------------------------------
    // 7. ER Shapes, High-Cut Input Filter & Studio Mix Law
    // -------------------------------------------------------------------------
    std::cout << "\n[7] ER Shapes, Input High-Cut Filter & Studio Mix Law\n";
    {
        const double fs = 48000.0;
        // Compare ER time centroid of TightBooth vs Cathedral
        auto measureERCentroidMs = [fs] (ERShape shape)
        {
            TrueStereoEarlyReflections er;
            er.prepare (fs, 2.6f);
            er.setShape (shape, true);
            const size_t N = static_cast<size_t> (0.20 * fs);
            double sumT = 0.0, sumE = 0.0;
            for (size_t n = 0; n < N; ++n)
            {
                const float inL = (n == 0) ? 1.0f : 0.0f;
                float outL = 0.0f, outR = 0.0f;
                er.processSample (inL, 0.0f, 1.0f, 0.35f, outL, outR);
                const double e = static_cast<double> (outL) * outL + static_cast<double> (outR) * outR;
                sumT += (static_cast<double> (n) * 1000.0 / fs) * e;
                sumE += e;
            }
            return (sumE > 1e-12) ? (sumT / sumE) : 0.0;
        };

        const double cBooth = measureERCentroidMs (ERShape::CloseBooth);
        const double cTile  = measureERCentroidMs (ERShape::TiledRoom);
        const double cRoom  = measureERCentroidMs (ERShape::StudioRoom);
        const double cClub  = measureERCentroidMs (ERShape::JazzClub);
        const double cScore = measureERCentroidMs (ERShape::ScoringStage);
        const double cHall  = measureERCentroidMs (ERShape::ShoeboxHall);
        const double cCath  = measureERCentroidMs (ERShape::CathedralNave);
        const double cGar   = measureERCentroidMs (ERShape::ConcreteGarage);
        const double cYard  = measureERCentroidMs (ERShape::OpenCourtyard);
        std::cout << "    12 ER 3D centroids: Booth=" << cBooth << "ms  Tile=" << cTile
                  << "ms  Room=" << cRoom << "ms  Club=" << cClub << "ms  Scoring=" << cScore
                  << "ms  Hall=" << cHall << "ms  Cathedral=" << cCath
                  << "ms  Garage=" << cGar << "ms  Courtyard=" << cYard << "ms\n";
        check (cBooth < cRoom && cRoom < cHall && cHall < cCath,
               "3D ER geometries progress monotonically from Close Booth to Cathedral Nave");
        check (cYard > 15.0 && cGar > 10.0 && cTile > 3.0,
               "New 3D geometries (Tiled Room, Concrete Garage, Open Courtyard) generate valid reflections");

        // Verify non-uniform tap clustering (stdDev of inter-tap gaps > 0.35 * meanGap)
        const auto& hallPat = TrueStereoEarlyReflections::getPattern (ERShape::ShoeboxHall);
        std::vector<double> gaps;
        for (size_t i = 1; i < TrueStereoEarlyReflections::kTapsPerChannel; ++i)
            gaps.push_back (hallPat.tapsL[i].timeMs - hallPat.tapsL[i - 1].timeMs);
        double meanGap = std::accumulate (gaps.begin(), gaps.end(), 0.0) / static_cast<double> (gaps.size());
        double varGap = 0.0;
        for (double g : gaps) varGap += (g - meanGap) * (g - meanGap);
        const double cvGap = std::sqrt (varGap / static_cast<double> (gaps.size())) / std::max (meanGap, 1e-6);
        std::cout << "    Shoebox Hall 21-tap spacing CV (non-uniformity) = " << cvGap << "\n";
        check (cvGap > 0.35, "3D Image-Source taps exhibit realistic non-uniform clustering (CV > 0.35)");

        // Verify 70s extreme RT60 filter passivity & theoretical accuracy
        const double rt70 = JotAbsorptionFilter::computeTheoreticalRT60 (1000.0, fs, 70.0, 1.0, 240.0, 1.0, 4800.0);
        std::cout << "    Theoretical RT60 @ 70.0s setting = " << rt70 << "s\n";
        check (std::abs (rt70 - 70.0) < 0.5, "70.0s RT60 reaches full target without clamping");

        // Verify High-Cut attenuates 8 kHz when set to 2.0 kHz
        EngineParameters pOpen, pDark;
        pOpen.mix = 1.0f; pOpen.highCutHz = 20000.0f; pOpen.highDecayMult = 1.0f;
        pDark.mix = 1.0f; pDark.highCutHz = 2000.0f;  pDark.highDecayMult = 1.0f;
        auto irOpen = captureIR (pOpen, fs, 0.8, 1.0f, 1.0f);
        auto irDark = captureIR (pDark, fs, 0.8, 1.0f, 1.0f);
        auto hfOpen = filterBand (irOpen.L, fs, 8000.0);
        auto hfDark = filterBand (irDark.L, fs, 8000.0);
        double eOpen = 0.0, eDark = 0.0;
        for (size_t i = 0; i < hfOpen.size(); ++i)
        {
            eOpen += hfOpen[i] * hfOpen[i];
            eDark += hfDark[i] * hfDark[i];
        }
        const double attenDb = 10.0 * std::log10 ((eOpen + 1e-15) / (eDark + 1e-15));
        std::cout << "    High-Cut 2 kHz attenuation at 8 kHz: " << attenDb << " dB\n";
        check (attenDb > 18.0, "Input High-Cut cleanly attenuates 8 kHz (> 18 dB)");

        // Verify Studio Mix Law properties
        float d0, w0, d25, w25, d50, w50, d100, w100;
        RoomHHN16Engine::computeMixGains (0.0f,  d0,   w0);
        RoomHHN16Engine::computeMixGains (0.25f, d25,  w25);
        RoomHHN16Engine::computeMixGains (0.50f, d50,  w50);
        RoomHHN16Engine::computeMixGains (1.00f, d100, w100);
        std::cout << "    Mix Law: 0%(" << d0 << "," << w0 << ") 25%(" << d25 << "," << w25
                  << ") 50%(" << d50 << "," << w50 << ") 100%(" << d100 << "," << w100 << ")\n";
        check (d0 == 1.0f && w0 == 0.0f, "Mix 0% is pure dry");
        check (d25 == 1.0f && d50 == 1.0f, "Dry stays at 1.0 (0 dB) across 0%..50% insert range");
        check (std::abs (w25 - 0.25f) < 1e-5f && std::abs (w50 - 0.50f) < 1e-5f,
               "Linear wet scaling delivers full, predictable studio level");
        check (std::abs (d100) < 1e-5f && w100 == 1.0f, "Mix 100% is pure 0 dB wet");

        // Verify ER / Late Balance direction (0% = ER ONLY, zero late tail after 150ms)
        EngineParameters pPureER;
        pPureER.mix = 1.0f;
        pPureER.preDelayMs = 0.0f;
        pPureER.roomSizeMeters = 18.0f;
        pPureER.erShape = ERShape::StudioRoom;
        pPureER.erLevel = 0.0f; // Left = 100% ER ONLY
        pPureER.decaySec = 4.0f;
        auto irPureER = captureIR (pPureER, fs, 0.5, 1.0f, 1.0f);
        const double erEarlyE = windowEnergy (irPureER.L, 0, static_cast<size_t> (0.08 * fs));
        const double erLateE  = windowEnergy (irPureER.L, static_cast<size_t> (0.15 * fs), irPureER.L.size());
        std::cout << "    Pure ER (0% / Left): earlyEnergy=" << erEarlyE << "  lateEnergy(>150ms)=" << erLateE << "\n";
        check (erEarlyE > 0.15 && erLateE < 1.0e-7, "ER / Late = 0% (Left) is 100% ER with zero late tail");

        // Measure steady-state Wet-to-Dry RMS calibration (dB) on stereo broadband noise
        auto measureWetRmsDb = [fs] (float erLate, float decaySec)
        {
            RoomHHN16Engine eng;
            eng.prepare (fs, 256);
            EngineParameters p;
            p.mix = 1.0f;
            p.erLevel = erLate;
            p.decaySec = decaySec;
            p.roomSizeMeters = 18.0f;
            p.highCutHz = 16000.0f;
            eng.applyParameters (p, true);

            uint32_t s1 = 0x13579BDFu, s2 = 0x2468ACE1u;
            auto rnd = [] (uint32_t& s) -> float
            {
                s = s * 1664525u + 1013904223u;
                return (static_cast<float> (s & 0xFFFFu) / 32768.0f) - 1.0f;
            };

            // Simple pink-like 1-pole tilt (~-3dB/oct feel) for realistic music spectrum
            float pinkL = 0.0f, pinkR = 0.0f;
            std::vector<float> bL (256), bR (256);
            double dryE = 0.0, wetE = 0.0;
            const int totalBlocks = static_cast<int> ((4.0 * fs) / 256.0);
            for (int b = 0; b < totalBlocks; ++b)
            {
                for (int n = 0; n < 256; ++n)
                {
                    pinkL = 0.85f * pinkL + 0.15f * rnd (s1);
                    pinkR = 0.85f * pinkR + 0.15f * rnd (s2);
                    bL[n] = pinkL;
                    bR[n] = pinkR;
                    if (b >= totalBlocks / 2)
                        dryE += static_cast<double> (pinkL) * pinkL + static_cast<double> (pinkR) * pinkR;
                }
                eng.processBlock (bL.data(), bR.data(), 256, p);
                if (b >= totalBlocks / 2)
                {
                    for (int n = 0; n < 256; ++n)
                        wetE += static_cast<double> (bL[n]) * bL[n] + static_cast<double> (bR[n]) * bR[n];
                }
            }
            return 10.0 * std::log10 ((wetE + 1e-12) / (dryE + 1e-12));
        };

        const double dbER   = measureWetRmsDb (0.0f, 1.5f);
        const double dbMid  = measureWetRmsDb (0.5f, 1.5f);
        const double dbLate = measureWetRmsDb (1.0f, 1.5f);
        const double dbLong = measureWetRmsDb (0.7f, 6.0f);
        std::cout << "    Wet/Dry RMS @ Mix=100% (music-like noise): "
                  << "ER_ONLY=" << dbER << " dB  50/50=" << dbMid
                  << " dB  LATE_ONLY=" << dbLate << " dB  Hall_6s=" << dbLong << " dB\n";
        check (dbMid > -3.0 && dbMid < 3.5, "Balanced 50/50 wet level calibrated near 0 dB unity (+/-3 dB)");
        check (std::abs (dbER - dbLate) < 3.5, "ER ONLY and LATE ONLY are well level-matched (< 3.5 dB)");
    }

    std::cout << "\n========================================\n";
    if (failures == 0)
        std::cout << "ALL CHECKS PASSED (0 failures)\n";
    else
        std::cout << "VERIFICATION FAILED (" << failures << " failures)\n";

    return failures == 0 ? 0 : 1;
}
