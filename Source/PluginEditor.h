/*
  ==============================================================================

    Room HH-N16 - Custom JUCE Studio Editor

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UI/ReverbVisualizer.h"
#include "UI/RoomHHN16LookAndFeel.h"
#include <memory>
#include <vector>

class RoomHHN16AudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int kBaseWidth  = 920;
    static constexpr int kBaseHeight = 565;

    explicit RoomHHN16AudioProcessorEditor (RoomHHN16AudioProcessor&);
    ~RoomHHN16AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct LabeledKnob : public juce::Component
    {
        LabeledKnob (juce::AudioProcessorValueTreeState& apvts,
                     const char* paramID,
                     const juce::String& displayName,
                     juce::Colour accentColour);

        void resized() override;

        juce::Label titleLabel;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct SectionPanel : public juce::Component
    {
        SectionPanel (const juce::String& title, juce::Colour accent);

        void paint (juce::Graphics& g) override;
        void resized() override;
        void addKnob (std::unique_ptr<LabeledKnob> knob);
        void addHeaderAccessory (juce::Component* accessory, int widthPx);

        juce::String titleText;
        juce::Colour accentColour;
        std::vector<std::unique_ptr<LabeledKnob>> knobs;
        std::vector<std::pair<juce::Component*, int>> headerAccessories;
    };

    /**
     * Unified 4-knob panel split cleanly into two labeled 2-knob subsections
     * (INPUT FILTER | MODULATION) so the overall layout forms an exact 2x2 grid.
     */
    struct SplitSectionPanel : public juce::Component
    {
        SplitSectionPanel (const juce::String& leftTitle, juce::Colour leftAccent,
                           const juce::String& rightTitle, juce::Colour rightAccent);

        void paint (juce::Graphics& g) override;
        void resized() override;
        void addKnob (std::unique_ptr<LabeledKnob> knob);

        juce::String leftTitleText;
        juce::Colour leftAccentColour;
        juce::String rightTitleText;
        juce::Colour rightAccentColour;
        std::vector<std::unique_ptr<LabeledKnob>> knobs;
    };

    /**
     * ComboBox-styled preset button that rescans the external XML preset directory
     * on click and opens a recursive folder/submenu PopupMenu.
     */
    struct PresetSelectorButton : public juce::Button
    {
        PresetSelectorButton();
        void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    };

    /**
     * Fixed-coordinate logical canvas (920x565) scaled proportionally via AffineTransform
     * so all vector graphics, knobs, labels, and visualizer scale cleanly together.
     */
    struct ScaledContentView : public juce::Component
    {
        explicit ScaledContentView (RoomHHN16AudioProcessorEditor& owner);
        void paint (juce::Graphics& g) override;
        void resized() override;

        RoomHHN16AudioProcessorEditor& owner_;
    };

    void updatePresetLabel();
    void selectPreset (int index);
    void showPresetMenu();
    void showSavePresetDialog();
    void openPresetFolder();

    RoomHHN16AudioProcessor& audioProcessor_;
    roomhhn16::ui::RoomHHN16LookAndFeel lookAndFeel_;
    ScaledContentView content_;

    // Header external XML preset controls (< [Preset Menu] > [SAVE])
    juce::TextButton prevPresetBtn_ { "<" };
    PresetSelectorButton presetMenuBtn_;
    juce::TextButton nextPresetBtn_ { ">" };
    juce::TextButton savePresetBtn_ { "SAVE" };
    std::unique_ptr<juce::FileChooser> fileChooser_;

    // ER Shape selector & Mix Lock toggle mounted in True-Stereo & Mix panel header
    juce::ComboBox erShapeBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> erShapeAttachment_;
    juce::TextButton mixLockBtn_ { "LOCK" };

    // Central dual-mode visualizer + stereo/correlation meters
    std::unique_ptr<roomhhn16::ui::ReverbVisualizer> visualizer_;

    // Exact 2x2 symmetrical parameter panels (4 knobs each = 8 top, 8 bottom)
    SectionPanel spacePanel_           { "SPACE",             roomhhn16::ui::Palette::accentAmber };
    SectionPanel stereoPanel_          { "TRUE-STEREO & MIX", roomhhn16::ui::Palette::accentTeal  };
    SectionPanel absorptionPanel_      { "ABSORPTION / RT60", roomhhn16::ui::Palette::accentCoral };
    SplitSectionPanel filterModPanel_  { "INPUT FILTER",      roomhhn16::ui::Palette::accentCoral,
                                         "MODULATION",        roomhhn16::ui::Palette::accentBlue  };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomHHN16AudioProcessorEditor)
};
