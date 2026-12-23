#pragma once

#include <JuceHeader.h>
#include "../DSP/AbsorptionFilter.h"
#include "../DSP/EarlyReflections.h"
#include "../DSP/RoomHHN16Engine.h"
#include "RoomHHN16LookAndFeel.h"
#include <cmath>
#include <functional>

namespace roomhhn16::ui
{

/**
 * Dual-mode interactive reverb visualizer & live stereo meter:
 *  - ENVELOPE mode: Pre-Delay, live active True-Stereo ER impulse stems (L in Teal, R in Amber),
 *                   and 3-band RT60 decay envelopes (Low / Mid / High).
 *  - RT60 mode:     Analytical frequency-dependent reverberation time across 20 Hz - 20 kHz
 *                   with Low/High Crossover markers and honest Input HPF / LPF attenuation zones.
 *  - Right strip:   Live L/R dB output meter + real-time stereo correlation indicator.
 *
 * Performance:
 *  - Static plot (grid, text, gradients, ER stems, RT60 curve) is cached into a HiDPI
 *    offscreen juce::Image and only re-rendered when a plotted parameter, tab, or size changes.
 *  - The 30 Hz timer repaints only the 92 px meter strip (and skips entirely when silent).
 *  - Single JotAbsorptionFilter probe per curve render (instead of 129x per frame).
 */
class ReverbVisualizer : public juce::Component, private juce::Timer
{
public:
    enum class ViewMode { Envelope, SpectrumRT60 };

    struct MeterData
    {
        float levelL = 0.0f;
        float levelR = 0.0f;
        float correlation = 0.0f;
        double sampleRate = 48000.0;
    };

    ReverbVisualizer (std::function<dsp::EngineParameters()> paramGetter,
                      std::function<MeterData()> meterGetter)
        : getParams_ (std::move (paramGetter)),
          getMeters_ (std::move (meterGetter))
    {
        envelopeBtn_.setButtonText ("ENVELOPE");
        envelopeBtn_.setClickingTogglesState (true);
        envelopeBtn_.setRadioGroupId (101);
        envelopeBtn_.setToggleState (true, juce::dontSendNotification);
        envelopeBtn_.onClick = [this]
        {
            if (viewMode_ != ViewMode::Envelope)
            {
                viewMode_ = ViewMode::Envelope;
                plotCacheValid_ = false;
                repaint();
            }
        };

        spectrumBtn_.setButtonText ("RT60");
        spectrumBtn_.setClickingTogglesState (true);
        spectrumBtn_.setRadioGroupId (101);
        spectrumBtn_.onClick = [this]
        {
            if (viewMode_ != ViewMode::SpectrumRT60)
            {
                viewMode_ = ViewMode::SpectrumRT60;
                plotCacheValid_ = false;
                repaint();
            }
        };

        addAndMakeVisible (envelopeBtn_);
        addAndMakeVisible (spectrumBtn_);

        startTimerHz (30);
    }

    ~ReverbVisualizer() override { stopTimer(); }

    void resized() override
    {
        auto inner = getLocalBounds().reduced (10, 8);
        meterRepaintBounds_ = inner.removeFromRight (92).expanded (8, 4);

        auto topRow = inner.removeFromTop (22);
        auto toggleArea = topRow.removeFromLeft (168);
        envelopeBtn_.setBounds (toggleArea.removeFromLeft (80));
        toggleArea.removeFromLeft (6);
        spectrumBtn_.setBounds (toggleArea.removeFromLeft (72));

        plotCacheValid_ = false;
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        if (bounds.isEmpty())
            return;

        const auto params = getParams_();
        const auto meters = getMeters_();

        const float scale = std::max (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int cacheW = std::max (1, static_cast<int> (std::ceil (bounds.getWidth() * scale)));
        const int cacheH = std::max (1, static_cast<int> (std::ceil (bounds.getHeight() * scale)));

        const bool needsRebuild = ! plotCacheValid_
                               || ! plotCache_.isValid()
                               || plotCache_.getWidth() != cacheW
                               || plotCache_.getHeight() != cacheH
                               || cachedViewMode_ != viewMode_
                               || std::abs (meters.sampleRate - cachedSampleRate_) > 1.0
                               || ! plotParamsEqual (params, cachedParams_);

        if (needsRebuild)
        {
            if (! plotCache_.isValid() || plotCache_.getWidth() != cacheW || plotCache_.getHeight() != cacheH)
                plotCache_ = juce::Image (juce::Image::ARGB, cacheW, cacheH, true);
            else
                plotCache_.clear (plotCache_.getBounds());

            juce::Graphics cg (plotCache_);
            cg.addTransform (juce::AffineTransform::scale (scale));

            // Outer display frame
            cg.setColour (Palette::displayBg);
            cg.fillRoundedRectangle (bounds, 8.0f);
            cg.setColour (Palette::panelBorder);
            cg.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

            auto inner = bounds.reduced (10.0f, 8.0f);
            inner.removeFromRight (102.0f); // reserve right-hand meter panel + gap

            auto headerArea = inner.removeFromTop (24.0f);
            drawHeaderLegend (cg, headerArea, params);

            auto plotArea = inner.reduced (2.0f, 4.0f);
            if (viewMode_ == ViewMode::Envelope)
                drawEnvelopeView (cg, plotArea, params, meters.sampleRate);
            else
                drawSpectrumView (cg, plotArea, params, meters.sampleRate);

            cachedParams_ = params;
            cachedViewMode_ = viewMode_;
            cachedSampleRate_ = meters.sampleRate;
            plotCacheValid_ = true;
        }

        // Blit cached static frame & plot (clipped automatically by JUCE to dirty region)
        g.drawImage (plotCache_, bounds, juce::RectanglePlacement::stretchToFit);

        // Draw only the live meters on top
        auto inner = bounds.reduced (10.0f, 8.0f);
        auto meterArea = inner.removeFromRight (92.0f);
        drawMeters (g, meterArea, meters);
        lastMeters_ = meters;
    }

private:
    static bool plotParamsEqual (const dsp::EngineParameters& a, const dsp::EngineParameters& b) noexcept
    {
        auto eq = [] (float x, float y) noexcept { return std::abs (x - y) <= 1.0e-4f; };
        return a.erShape == b.erShape
            && eq (a.roomSizeMeters, b.roomSizeMeters)
            && eq (a.preDelayMs,     b.preDelayMs)
            && eq (a.decaySec,       b.decaySec)
            && eq (a.diffusion,      b.diffusion)
            && eq (a.lowDecayMult,   b.lowDecayMult)
            && eq (a.lowXoverHz,     b.lowXoverHz)
            && eq (a.highDecayMult,  b.highDecayMult)
            && eq (a.highXoverHz,    b.highXoverHz)
            && eq (a.lowCutHz,       b.lowCutHz)
            && eq (a.highCutHz,      b.highCutHz)
            && eq (a.erLevel,        b.erLevel);
    }

    void timerCallback() override
    {
        if (! isShowing())
            return;

        const auto params = getParams_();
        const auto meters = getMeters_();

        if (! plotCacheValid_
            || std::abs (meters.sampleRate - cachedSampleRate_) > 1.0
            || ! plotParamsEqual (params, cachedParams_))
        {
            plotCacheValid_ = false;
            repaint();
            return;
        }

        const bool metersChanged = std::abs (meters.levelL - lastMeters_.levelL) > 5.0e-4f
                                || std::abs (meters.levelR - lastMeters_.levelR) > 5.0e-4f
                                || std::abs (meters.correlation - lastMeters_.correlation) > 2.0e-3f;
        if (metersChanged)
            repaint (meterRepaintBounds_);
    }

    void drawHeaderLegend (juce::Graphics& g, juce::Rectangle<float> area, const dsp::EngineParameters& p)
    {
        auto legendArea = area.withTrimmedLeft (168.0f);
        g.setFont (juce::FontOptions (11.5f));

        if (viewMode_ == ViewMode::Envelope)
        {
            auto drawChip = [&] (const juce::String& label, juce::Colour col)
            {
                auto chip = legendArea.removeFromRight (74.0f);
                g.setColour (col);
                g.fillEllipse (chip.getX(), chip.getCentreY() - 3.5f, 7.0f, 7.0f);
                g.setColour (Palette::textMuted);
                g.drawText (label, chip.withTrimmedLeft (11.0f), juce::Justification::centredLeft, false);
            };
            drawChip ("HIGH", Palette::accentBlue);
            drawChip ("MID",  Palette::accentAmber);
            drawChip ("LOW",  Palette::accentCoral);
            drawChip ("ER L/R", Palette::accentTeal);
        }
        else
        {
            const juce::String info = "LOW "
                + juce::String (p.decaySec * p.lowDecayMult, 2) + "s   |   MID "
                + juce::String (p.decaySec, 2) + "s   |   HIGH "
                + juce::String (p.decaySec * p.highDecayMult, 2) + "s";
            g.setColour (Palette::textMuted);
            g.drawText (info, legendArea, juce::Justification::centredRight, false);
        }
    }

    void drawEnvelopeView (juce::Graphics& g, juce::Rectangle<float> area,
                           const dsp::EngineParameters& p, double sampleRate)
    {
        const double fs = std::max (sampleRate, 44100.0);
        const float sizeScale = dsp::metersToSizeScale (p.roomSizeMeters);

        constexpr double refDelaySec = 0.050;
        dsp::JotAbsorptionFilter probe;
        probe.configure (fs, refDelaySec, p.decaySec, p.lowDecayMult, p.lowXoverHz, p.highDecayMult, p.highXoverHz);

        const double rtLow  = probe.rt60At (125.0,  fs, refDelaySec);
        const double rtMid  = probe.rt60At (1000.0, fs, refDelaySec);
        const double rtHigh = probe.rt60At (6000.0, fs, refDelaySec);

        const float maxRt = static_cast<float> (std::max ({ rtLow, rtMid, rtHigh, 0.5 }));
        const float preSec = p.preDelayMs * 0.001f;
        const float totalTimeSec = std::max (0.6f, preSec + maxRt * 1.05f);

        auto timeToX = [&] (float sec) -> float
        {
            return area.getX() + (sec / totalTimeSec) * area.getWidth();
        };
        auto dbToY = [&] (float db) -> float
        {
            const float norm = std::clamp ((db + 60.0f) / 60.0f, 0.0f, 1.0f);
            return area.getBottom() - norm * area.getHeight();
        };

        // Subtle horizontal dB grid (-20, -40 dB; -40 dB marks typical mix audible floor)
        g.setFont (juce::FontOptions (10.0f));
        for (float db : { -20.0f, -40.0f })
        {
            const float y = dbToY (db);
            g.setColour (db < -35.0f ? Palette::accentAmber.withAlpha (0.16f) : Palette::gridLine);
            g.drawHorizontalLine (static_cast<int> (y), area.getX(), area.getRight());
            g.setColour (Palette::textMuted.withAlpha (0.55f));
            g.drawText (juce::String (static_cast<int> (db)) + " dB",
                        juce::Rectangle<float> (area.getX() + 2.0f, y - 12.0f, 44.0f, 12.0f),
                        juce::Justification::centredLeft, false);
        }

        // Time grid lines (adaptive clean step up to 100+ seconds)
        const float timeStep = (totalTimeSec > 60.0f) ? 15.0f
                             : (totalTimeSec > 30.0f) ? 10.0f
                             : (totalTimeSec > 16.0f) ? 5.0f
                             : (totalTimeSec > 9.0f)  ? 2.5f
                             : (totalTimeSec > 4.5f)  ? 1.5f
                             : (totalTimeSec > 2.2f)  ? 1.0f
                             : (totalTimeSec > 1.0f)  ? 0.5f : 0.2f;
        for (float t = timeStep; t < totalTimeSec; t += timeStep)
        {
            const float x = timeToX (t);
            g.setColour (Palette::gridLine);
            g.drawVerticalLine (static_cast<int> (x), area.getY(), area.getBottom());
            g.setColour (Palette::textMuted.withAlpha (0.6f));
            const juce::String lbl = (t >= 1.0f) ? (juce::String (t, (std::fmod (t, 1.0f) < 0.05f ? 0 : 1)) + "s")
                                                 : (juce::String (static_cast<int> (t * 1000.0f)) + "ms");
            g.drawText (lbl, juce::Rectangle<float> (x - 18.0f, area.getBottom() - 13.0f, 36.0f, 12.0f),
                        juce::Justification::centred, false);
        }

        // Pre-Delay shaded region
        const float preX = timeToX (preSec);
        if (p.preDelayMs > 0.5f)
        {
            g.setColour (Palette::accentTeal.withAlpha (0.08f));
            g.fillRect (area.getX(), area.getY(), preX - area.getX(), area.getHeight());
            g.setColour (Palette::accentTeal.withAlpha (0.45f));
            g.drawVerticalLine (static_cast<int> (preX), area.getY(), area.getBottom());
        }

        // Compute equal-power ER / Late balance gains for honest visual response
        float erGain = 0.7071f;
        float lateGain = 0.7071f;
        dsp::RoomHHN16Engine::computeErLateGains (p.erLevel, erGain, lateGain);

        // 3-band FDN decay envelopes (attack softens slightly with diffusion, level tracks Late balance)
        const float onsetSec = preSec + (0.020f + 0.014f * p.diffusion) * sizeScale;
        if (lateGain > 0.01f)
        {
            const float lateTopDb = std::max (-55.0f, -2.0f + 20.0f * std::log10 (lateGain));
            const float dropNeededDb = lateTopDb - (-60.0f);
            auto drawDecayBand = [&] (double rtSec, juce::Colour col, float fillAlpha)
            {
                juce::Path linePath;
                juce::Path fillPath;
                const float startX = timeToX (onsetSec);
                const float topY = dbToY (lateTopDb);
                const float botY = area.getBottom();

                linePath.startNewSubPath (preX, botY);
                linePath.quadraticTo ((preX + startX) * 0.5f, topY, startX, topY);

                // Exact -60 dB/RT60 slope intersection with the -60 dB floor
                const float timeToFloor = static_cast<float> (std::max (rtSec, 0.05)) * (dropNeededDb / 60.0f);
                const float endSec = std::min (totalTimeSec, onsetSec + timeToFloor);
                const float endX = timeToX (endSec);
                const float endDb = lateTopDb - 60.0f * ((endSec - onsetSec) / static_cast<float> (std::max (rtSec, 0.05)));
                linePath.lineTo (endX, dbToY (endDb));

                fillPath = linePath;
                fillPath.lineTo (endX, botY);
                fillPath.lineTo (preX, botY);
                fillPath.closeSubPath();

                juce::ColourGradient grad (col.withAlpha (fillAlpha * lateGain), startX, topY,
                                           col.withAlpha (0.0f), endX, botY, false);
                g.setGradientFill (grad);
                g.fillPath (fillPath);

                g.setColour (col.withAlpha (0.9f * std::sqrt (lateGain)));
                g.strokePath (linePath, juce::PathStrokeType (1.8f));
            };

            drawDecayBand (rtLow,  Palette::accentCoral, 0.16f);
            drawDecayBand (rtMid,  Palette::accentAmber, 0.20f);
            drawDecayBand (rtHigh, Palette::accentBlue,  0.14f);
        }

        // Active True-Stereo 3D Image-Source ER stems (21 taps L in Teal, 21 taps R in Amber)
        if (erGain > 0.01f)
        {
            const auto& pat = dsp::TrueStereoEarlyReflections::getPattern (p.erShape);
            float maxTapMag = 0.05f;
            for (size_t i = 0; i < dsp::TrueStereoEarlyReflections::kTapsPerChannel; ++i)
            {
                maxTapMag = std::max (maxTapMag, std::max (std::abs (pat.tapsL[i].gainL),
                                                           std::abs (pat.tapsR[i].gainR)));
            }

            for (size_t i = 0; i < dsp::TrueStereoEarlyReflections::kTapsPerChannel; ++i)
            {
                const float tL = preSec + (pat.tapsL[i].timeMs * sizeScale + pat.tapsL[i].itdLms) * 0.001f;
                const float xL = timeToX (tL);
                const float ampL = (std::abs (pat.tapsL[i].gainL) / maxTapMag) * erGain;
                const float hL = std::clamp (ampL, 0.0f, 1.0f) * area.getHeight() * 0.85f;
                if (xL <= area.getRight() && hL > 1.5f)
                {
                    g.setColour (Palette::accentTeal.withAlpha (0.85f));
                    g.drawLine (xL, area.getBottom(), xL, area.getBottom() - hL, 1.5f);
                    g.fillEllipse (xL - 1.8f, area.getBottom() - hL - 1.8f, 3.6f, 3.6f);
                }

                const float tR = preSec + (pat.tapsR[i].timeMs * sizeScale + pat.tapsR[i].itdRms) * 0.001f;
                const float xR = timeToX (tR);
                const float ampR = (std::abs (pat.tapsR[i].gainR) / maxTapMag) * erGain;
                const float hR = std::clamp (ampR, 0.0f, 1.0f) * area.getHeight() * 0.85f;
                if (xR <= area.getRight() && hR > 1.5f)
                {
                    g.setColour (Palette::accentAmber.withAlpha (0.72f));
                    g.drawLine (xR, area.getBottom(), xR, area.getBottom() - hR, 1.3f);
                }
            }
        }
    }

    void drawSpectrumView (juce::Graphics& g, juce::Rectangle<float> area,
                           const dsp::EngineParameters& p, double sampleRate)
    {
        const double fs = std::max (sampleRate, 44100.0);
        constexpr double minHz = 20.0;
        constexpr double maxHz = 20000.0;
        const double logRatio = std::log10 (maxHz / minHz);

        auto freqToX = [&] (double hz) -> float
        {
            const double norm = std::log10 (std::clamp (hz, minHz, maxHz) / minHz) / logRatio;
            return area.getX() + static_cast<float> (norm) * area.getWidth();
        };

        const float maxScaleRt = std::max (1.5f, p.decaySec * std::max (1.15f, p.lowDecayMult * 1.1f));
        auto rtToY = [&] (double rt) -> float
        {
            const float norm = std::clamp (static_cast<float> (rt) / maxScaleRt, 0.0f, 1.0f);
            return area.getBottom() - norm * (area.getHeight() - 8.0f);
        };

        // Vertical log frequency grid
        g.setFont (juce::FontOptions (10.0f));
        for (double hz : { 50.0, 100.0, 250.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float x = freqToX (hz);
            g.setColour (Palette::gridLine);
            g.drawVerticalLine (static_cast<int> (x), area.getY(), area.getBottom());
            g.setColour (Palette::textMuted.withAlpha (0.6f));
            const juce::String lbl = (hz >= 1000.0) ? (juce::String (static_cast<int> (hz / 1000.0)) + "k")
                                                    : juce::String (static_cast<int> (hz));
            g.drawText (lbl, juce::Rectangle<float> (x - 16.0f, area.getBottom() - 13.0f, 32.0f, 12.0f),
                        juce::Justification::centred, false);
        }

        // Horizontal RT60 grid
        for (int step = 1; step <= 3; ++step)
        {
            const float rtVal = maxScaleRt * (static_cast<float> (step) / 4.0f);
            const float y = rtToY (rtVal);
            g.setColour (Palette::gridLine);
            g.drawHorizontalLine (static_cast<int> (y), area.getX(), area.getRight());
            g.setColour (Palette::textMuted.withAlpha (0.55f));
            g.drawText (juce::String (rtVal, 1) + "s",
                        juce::Rectangle<float> (area.getX() + 2.0f, y - 12.0f, 36.0f, 12.0f),
                        juce::Justification::centredLeft, false);
        }

        // Input Filter (HPF / LPF) stopband shading
        const float lowCutX = freqToX (p.lowCutHz);
        if (p.lowCutHz > 21.0f)
        {
            g.setColour (Palette::background.withAlpha (0.55f));
            g.fillRect (area.getX(), area.getY(), lowCutX - area.getX(), area.getHeight());
            g.setColour (Palette::textMuted.withAlpha (0.45f));
            g.drawVerticalLine (static_cast<int> (lowCutX), area.getY() + 12.0f, area.getBottom());
            g.drawText ("IN HPF", juce::Rectangle<float> (std::max (area.getX(), lowCutX - 24.0f), area.getY(), 48.0f, 12.0f),
                        juce::Justification::centred, false);
        }

        const float highCutX = freqToX (p.highCutHz);
        if (p.highCutHz < 19500.0f)
        {
            g.setColour (Palette::background.withAlpha (0.55f));
            g.fillRect (highCutX, area.getY(), area.getRight() - highCutX, area.getHeight());
            g.setColour (Palette::textMuted.withAlpha (0.45f));
            g.drawVerticalLine (static_cast<int> (highCutX), area.getY() + 12.0f, area.getBottom());
            g.drawText ("IN LPF", juce::Rectangle<float> (std::min (area.getRight() - 48.0f, highCutX - 24.0f), area.getY(), 48.0f, 12.0f),
                        juce::Justification::centred, false);
        }

        // Low & High Crossover markers
        auto drawMarker = [&] (double hz, const juce::String& name, juce::Colour col)
        {
            const float x = freqToX (hz);
            g.setColour (col.withAlpha (0.45f));
            const float dashLen = 4.0f;
            for (float y = area.getY() + 13.0f; y < area.getBottom() - 14.0f; y += dashLen * 2.0f)
                g.drawLine (x, y, x, std::min (y + dashLen, area.getBottom() - 14.0f), 1.0f);

            g.setColour (col.withAlpha (0.85f));
            g.drawText (name, juce::Rectangle<float> (x - 24.0f, area.getY(), 48.0f, 12.0f),
                        juce::Justification::centred, false);
        };
        drawMarker (p.lowXoverHz,  "LOW XO",  Palette::accentCoral);
        drawMarker (p.highXoverHz, "HIGH XO", Palette::accentBlue);

        // Configure a SINGLE absorption filter probe for all 129 frequency points
        constexpr double refDelaySec = 0.050;
        dsp::JotAbsorptionFilter probe;
        probe.configure (fs, refDelaySec, p.decaySec, p.lowDecayMult, p.lowXoverHz, p.highDecayMult, p.highXoverHz);

        // Build raw FDN RT60 curve (ghost) + Input-Filter-weighted active RT60 curve
        juce::Path rawCurve;
        juce::Path activeCurve;
        juce::Path activeFill;
        constexpr int kPoints = 128;

        for (int i = 0; i <= kPoints; ++i)
        {
            const double norm = static_cast<double> (i) / static_cast<double> (kPoints);
            const double hz = minHz * std::pow (maxHz / minHz, norm);
            const double rt = probe.rt60At (hz, fs, refDelaySec);

            // Real 12 dB/oct Butterworth input excitation weighting
            const double inputMag = dsp::HighPassBiquad::butterworthMagnitude (hz, p.lowCutHz)
                                  * dsp::LowPassBiquad::butterworthMagnitude (hz, p.highCutHz);

            const float x = area.getX() + static_cast<float> (norm) * area.getWidth();
            const float yRaw = rtToY (rt);
            const float yActive = rtToY (rt * inputMag);

            if (i == 0)
            {
                rawCurve.startNewSubPath (x, yRaw);
                activeCurve.startNewSubPath (x, yActive);
            }
            else
            {
                rawCurve.lineTo (x, yRaw);
                activeCurve.lineTo (x, yActive);
            }
        }

        // Subtle dashed ghost line of unattenuated FDN RT60 (visible inside cut bands)
        {
            juce::Path dashedGhost;
            const float dashes[2] = { 3.0f, 4.0f };
            juce::PathStrokeType (1.1f).createDashedStroke (dashedGhost, rawCurve, dashes, 2);
            g.setColour (Palette::accentAmber.withAlpha (0.28f));
            g.fillPath (dashedGhost);
        }

        activeFill = activeCurve;
        activeFill.lineTo (area.getRight(), area.getBottom());
        activeFill.lineTo (area.getX(), area.getBottom());
        activeFill.closeSubPath();

        juce::ColourGradient grad (Palette::accentCoral.withAlpha (0.28f), area.getX(), area.getY(),
                                   Palette::accentBlue.withAlpha (0.22f),  area.getRight(), area.getY(), false);
        grad.addColour (0.5, Palette::accentAmber.withAlpha (0.28f));
        g.setGradientFill (grad);
        g.fillPath (activeFill);

        g.setColour (Palette::accentAmber);
        g.strokePath (activeCurve, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawMeters (juce::Graphics& g, juce::Rectangle<float> area, const MeterData& m)
    {
        g.setColour (Palette::panelBorder);
        g.drawVerticalLine (static_cast<int> (area.getX() - 5.0f), area.getY(), area.getBottom());

        g.setFont (juce::FontOptions (10.5f));
        g.setColour (Palette::textMuted);
        g.drawText ("OUT L/R", area.removeFromTop (16.0f), juce::Justification::centred, false);

        // Stereo correlation bar at bottom
        auto corrArea = area.removeFromBottom (34.0f);
        g.setColour (Palette::textMuted);
        g.drawText ("CORR", corrArea.removeFromTop (13.0f), juce::Justification::centred, false);

        auto corrTrack = corrArea.reduced (4.0f, 6.0f);
        g.setColour (Palette::knobTrack);
        g.fillRoundedRectangle (corrTrack, 3.0f);

        const float centerX = corrTrack.getCentreX();
        const float corr = std::clamp (m.correlation, -1.0f, 1.0f);
        const float barW = std::abs (corr) * (corrTrack.getWidth() * 0.5f);
        const float barX = (corr >= 0.0f) ? centerX : (centerX - barW);

        g.setColour (corr >= 0.0f ? Palette::accentTeal : Palette::accentCoral);
        g.fillRoundedRectangle (barX, corrTrack.getY(), barW, corrTrack.getHeight(), 2.0f);
        g.setColour (Palette::textPrimary.withAlpha (0.6f));
        g.drawVerticalLine (static_cast<int> (centerX), corrTrack.getY() - 1.0f, corrTrack.getBottom() + 1.0f);

        // Vertical L / R RMS level meters
        auto meterBox = area.reduced (14.0f, 4.0f);
        const float barWidth = (meterBox.getWidth() - 8.0f) * 0.5f;
        auto barL = meterBox.removeFromLeft (barWidth);
        meterBox.removeFromLeft (8.0f);
        auto barR = meterBox.removeFromLeft (barWidth);

        auto drawBar = [&] (juce::Rectangle<float> r, float linearLevel)
        {
            g.setColour (Palette::knobTrack);
            g.fillRoundedRectangle (r, 3.0f);

            const float db = (linearLevel > 1.0e-5f) ? (20.0f * std::log10 (linearLevel)) : -60.0f;
            const float norm = std::clamp ((db + 60.0f) / 60.0f, 0.0f, 1.0f);
            const float fillH = norm * r.getHeight();
            if (fillH > 1.0f)
            {
                auto fillRect = r.withTop (r.getBottom() - fillH);
                juce::ColourGradient grad (Palette::accentCoral, r.getX(), r.getY(),
                                           Palette::accentTeal,  r.getX(), r.getBottom(), false);
                grad.addColour (0.25, Palette::accentAmber);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (fillRect, 3.0f);
            }
        };

        drawBar (barL, m.levelL);
        drawBar (barR, m.levelR);
    }

    std::function<dsp::EngineParameters()> getParams_;
    std::function<MeterData()> getMeters_;

    ViewMode viewMode_ = ViewMode::Envelope;
    juce::TextButton envelopeBtn_;
    juce::TextButton spectrumBtn_;

    juce::Image plotCache_;
    bool plotCacheValid_ = false;
    dsp::EngineParameters cachedParams_ {};
    ViewMode cachedViewMode_ = ViewMode::Envelope;
    double cachedSampleRate_ = 0.0;
    MeterData lastMeters_ {};
    juce::Rectangle<int> meterRepaintBounds_;
};

} // namespace roomhhn16::ui
