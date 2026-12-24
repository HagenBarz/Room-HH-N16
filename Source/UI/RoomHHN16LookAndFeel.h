#pragma once

#include <JuceHeader.h>

namespace roomhhn16::ui
{

namespace Palette
{
    inline const juce::Colour background   { 0xFF10141B };
    inline const juce::Colour panelBg      { 0xFF171D26 };
    inline const juce::Colour panelBorder  { 0xFF263142 };
    inline const juce::Colour displayBg    { 0xFF0C1016 };
    inline const juce::Colour gridLine     { 0xFF1E2735 };

    inline const juce::Colour accentAmber  { 0xFFE8A838 }; // Space / Late Reverb
    inline const juce::Colour accentTeal   { 0xFF45C4B0 }; // True-Stereo / ER / Mod
    inline const juce::Colour accentCoral  { 0xFFE07A5F }; // Tone / Absorption
    inline const juce::Colour accentBlue   { 0xFF5FA8E8 }; // Texture / Diffusion

    inline const juce::Colour textPrimary  { 0xFFEAF0F7 };
    inline const juce::Colour textMuted    { 0xFF8A97AA };
    inline const juce::Colour knobBody     { 0xFF202835 };
    inline const juce::Colour knobTrack    { 0xFF2A3445 };
}

class RoomHHN16LookAndFeel : public juce::LookAndFeel_V4
{
public:
    RoomHHN16LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, Palette::background);
        setColour (juce::Label::textColourId, Palette::textPrimary);
        setColour (juce::ComboBox::backgroundColourId, Palette::panelBg);
        setColour (juce::ComboBox::outlineColourId, Palette::panelBorder);
        setColour (juce::ComboBox::textColourId, Palette::textPrimary);
        setColour (juce::ComboBox::arrowColourId, Palette::accentAmber);
        setColour (juce::PopupMenu::backgroundColourId, Palette::panelBg);
        setColour (juce::PopupMenu::textColourId, Palette::textPrimary);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::accentAmber.withAlpha (0.22f));
        setColour (juce::PopupMenu::highlightedTextColourId, Palette::textPrimary);
        setColour (juce::TextButton::buttonColourId, Palette::panelBg);
        setColour (juce::TextButton::buttonOnColourId, Palette::accentAmber.withAlpha (0.22f));
        setColour (juce::TextButton::textColourOffId, Palette::textMuted);
        setColour (juce::TextButton::textColourOnId, Palette::accentAmber);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                    static_cast<float> (y),
                                                    static_cast<float> (width),
                                                    static_cast<float> (height)).reduced (4.0f);
        const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const bool isHovered = slider.isMouseOverOrDragging();

        // Outer track arc
        const float arcRadius = radius - 3.0f;
        const float arcThickness = 3.2f;

        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (Palette::knobTrack);
        g.strokePath (bgArc, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc
        if (sliderPosProportional > 0.001f)
        {
            juce::Path valArc;
            valArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);

            // Subtle glow behind active arc
            g.setColour (accent.withAlpha (isHovered ? 0.28f : 0.15f));
            g.strokePath (valArc, juce::PathStrokeType (arcThickness + 3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (isHovered ? accent.brighter (0.15f) : accent);
            g.strokePath (valArc, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Inner metallic dial cap
        const float capRadius = std::max (6.0f, radius - 9.0f);
        juce::ColourGradient capGrad (Palette::knobBody.brighter (0.16f), cx - capRadius * 0.35f, cy - capRadius * 0.45f,
                                      Palette::knobBody.darker (0.28f),   cx + capRadius * 0.45f, cy + capRadius * 0.55f,
                                      true);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f);

        // Rim bevel
        g.setColour (isHovered ? accent.withAlpha (0.55f) : Palette::panelBorder.brighter (0.2f));
        g.drawEllipse (cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f, 1.1f);

        // Crisp pointer indicator
        const float pointerLen = capRadius * 0.62f;
        const float pointerStart = capRadius * 0.22f;
        const float sinA = std::sin (angle);
        const float cosA = -std::cos (angle);

        g.setColour (Palette::textPrimary);
        g.drawLine (cx + sinA * pointerStart, cy + cosA * pointerStart,
                    cx + sinA * pointerLen,   cy + cosA * pointerLen,
                    2.2f);
    }

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto area = button.getLocalBounds().toFloat().reduced (0.5f);
        auto fill = backgroundColour;
        if (shouldDrawButtonAsDown)
            fill = fill.brighter (0.12f);
        else if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter (0.06f);

        g.setColour (fill);
        g.fillRoundedRectangle (area, 5.0f);

        g.setColour (button.getToggleState() ? Palette::accentAmber.withAlpha (0.7f) : Palette::panelBorder);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override
    {
        juce::ignoreUnused (isButtonDown, buttonY, buttonH);
        const auto area = juce::Rectangle<float> (0.5f, 0.5f, width - 1.0f, height - 1.0f);

        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (area, 5.0f);

        g.setColour (box.isMouseOver() ? Palette::accentAmber.withAlpha (0.65f) : Palette::panelBorder);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);

        // Minimal chevron arrow
        const float cx = static_cast<float> (buttonX + buttonW / 2);
        const float cy = static_cast<float> (height) * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
        arrow.lineTo (cx, cy + 2.5f);
        arrow.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (Palette::accentAmber);
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

} // namespace roomhhn16::ui
