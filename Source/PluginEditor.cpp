/*
  ==============================================================================

    Room HH-N16 - Custom JUCE Studio Editor

  ==============================================================================
*/

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Presets/PresetManager.h"

using namespace roomhhn16;
using namespace roomhhn16::ui;

//==============================================================================
RoomHHN16AudioProcessorEditor::LabeledKnob::LabeledKnob (
    juce::AudioProcessorValueTreeState& apvts,
    const char* paramID,
    const juce::String& displayName,
    juce::Colour accentColour)
{
    titleLabel.setText (displayName, juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    titleLabel.setColour (juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible (titleLabel);

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 18);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
    slider.setColour (juce::Slider::textBoxTextColourId, Palette::textPrimary);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    if (auto* param = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));
    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, paramID, slider);
}

void RoomHHN16AudioProcessorEditor::LabeledKnob::resized()
{
    auto area = getLocalBounds();
    titleLabel.setBounds (area.removeFromTop (18));
    slider.setBounds (area);
}

//==============================================================================
RoomHHN16AudioProcessorEditor::SectionPanel::SectionPanel (const juce::String& title, juce::Colour accent)
    : titleText (title), accentColour (accent)
{
}

void RoomHHN16AudioProcessorEditor::SectionPanel::addKnob (std::unique_ptr<LabeledKnob> knob)
{
    addAndMakeVisible (*knob);
    knobs.push_back (std::move (knob));
}

void RoomHHN16AudioProcessorEditor::SectionPanel::addHeaderAccessory (juce::Component* accessory, int widthPx)
{
    if (accessory != nullptr && widthPx > 0)
    {
        addAndMakeVisible (*accessory);
        headerAccessories.emplace_back (accessory, widthPx);
    }
}

void RoomHHN16AudioProcessorEditor::SectionPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (Palette::panelBg);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Subtle colored top accent bar
    g.setColour (accentColour.withAlpha (0.75f));
    g.fillRoundedRectangle (bounds.getX() + 12.0f, bounds.getY() + 1.0f, 34.0f, 2.5f, 1.25f);

    g.setColour (Palette::panelBorder);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    // Section title
    g.setColour (accentColour.withAlpha (0.90f));
    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    g.drawText (titleText,
                bounds.reduced (12.0f, 8.0f).removeFromTop (16.0f),
                juce::Justification::centredLeft, false);
}

void RoomHHN16AudioProcessorEditor::SectionPanel::resized()
{
    auto content = getLocalBounds().reduced (8, 6);
    auto headerBar = content.removeFromTop (24);

    // Layout header accessories from right to left (last added sits at far right)
    for (auto it = headerAccessories.rbegin(); it != headerAccessories.rend(); ++it)
    {
        it->first->setBounds (headerBar.removeFromRight (it->second).reduced (0, 1));
        headerBar.removeFromRight (5);
    }

    const int count = static_cast<int> (knobs.size());
    if (count <= 0) return;

    const int cellWidth = content.getWidth() / count;
    for (int i = 0; i < count; ++i)
    {
        auto cell = (i == count - 1) ? content : content.removeFromLeft (cellWidth);
        knobs[static_cast<size_t> (i)]->setBounds (cell.reduced (2, 2));
    }
}

//==============================================================================
RoomHHN16AudioProcessorEditor::SplitSectionPanel::SplitSectionPanel (
    const juce::String& leftTitle, juce::Colour leftAccent,
    const juce::String& rightTitle, juce::Colour rightAccent)
    : leftTitleText (leftTitle), leftAccentColour (leftAccent),
      rightTitleText (rightTitle), rightAccentColour (rightAccent)
{
}

void RoomHHN16AudioProcessorEditor::SplitSectionPanel::addKnob (std::unique_ptr<LabeledKnob> knob)
{
    addAndMakeVisible (*knob);
    knobs.push_back (std::move (knob));
}

void RoomHHN16AudioProcessorEditor::SplitSectionPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float midX = bounds.getCentreX();

    g.setColour (Palette::panelBg);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Left subsection accent bar & title
    g.setColour (leftAccentColour.withAlpha (0.75f));
    g.fillRoundedRectangle (bounds.getX() + 12.0f, bounds.getY() + 1.0f, 34.0f, 2.5f, 1.25f);

    // Right subsection accent bar & title
    g.setColour (rightAccentColour.withAlpha (0.75f));
    g.fillRoundedRectangle (midX + 12.0f, bounds.getY() + 1.0f, 34.0f, 2.5f, 1.25f);

    // Outer panel border
    g.setColour (Palette::panelBorder);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    // Subtle internal divider between Filter and Modulation
    g.setColour (Palette::panelBorder.withAlpha (0.55f));
    g.drawLine (midX, bounds.getY() + 10.0f, midX, bounds.getBottom() - 10.0f, 1.0f);

    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));

    auto leftHeader = juce::Rectangle<float> (bounds.getX() + 12.0f, bounds.getY() + 8.0f,
                                              bounds.getWidth() * 0.5f - 18.0f, 16.0f);
    g.setColour (leftAccentColour.withAlpha (0.90f));
    g.drawText (leftTitleText, leftHeader, juce::Justification::centredLeft, false);

    auto rightHeader = juce::Rectangle<float> (midX + 12.0f, bounds.getY() + 8.0f,
                                               bounds.getWidth() * 0.5f - 18.0f, 16.0f);
    g.setColour (rightAccentColour.withAlpha (0.90f));
    g.drawText (rightTitleText, rightHeader, juce::Justification::centredLeft, false);
}

void RoomHHN16AudioProcessorEditor::SplitSectionPanel::resized()
{
    auto content = getLocalBounds().reduced (8, 6);
    content.removeFromTop (24);

    const int count = static_cast<int> (knobs.size());
    if (count <= 0) return;

    const int cellWidth = content.getWidth() / count;
    for (int i = 0; i < count; ++i)
    {
        auto cell = (i == count - 1) ? content : content.removeFromLeft (cellWidth);
        knobs[static_cast<size_t> (i)]->setBounds (cell.reduced (2, 2));
    }
}

//==============================================================================
RoomHHN16AudioProcessorEditor::PresetSelectorButton::PresetSelectorButton()
    : juce::Button ("PresetSelector")
{
}

void RoomHHN16AudioProcessorEditor::PresetSelectorButton::paintButton (
    juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    auto fill = Palette::panelBg;
    if (shouldDrawButtonAsDown)
        fill = fill.brighter (0.10f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter (0.04f);

    g.setColour (fill);
    g.fillRoundedRectangle (area, 5.0f);

    g.setColour (shouldDrawButtonAsHighlighted ? Palette::accentAmber.withAlpha (0.65f) : Palette::panelBorder);
    g.drawRoundedRectangle (area, 5.0f, 1.0f);

    // Preset name text
    auto textArea = area.withTrimmedLeft (10.0f).withTrimmedRight (24.0f);
    g.setColour (Palette::textPrimary);
    g.setFont (juce::FontOptions (13.0f));
    g.drawFittedText (getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, 1);

    // Minimal amber chevron arrow
    const float cx = area.getRight() - 13.0f;
    const float cy = area.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (cx - 4.0f, cy - 2.0f);
    arrow.lineTo (cx, cy + 2.5f);
    arrow.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (Palette::accentAmber);
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
RoomHHN16AudioProcessorEditor::ScaledContentView::ScaledContentView (RoomHHN16AudioProcessorEditor& owner)
    : owner_ (owner)
{
}

void RoomHHN16AudioProcessorEditor::ScaledContentView::paint (juce::Graphics& g)
{
    juce::ColourGradient bgGrad (Palette::background.brighter (0.04f), 0.0f, 0.0f,
                                 Palette::background.darker (0.15f),   0.0f, static_cast<float> (getHeight()),
                                 false);
    g.setGradientFill (bgGrad);
    g.fillAll();

    // Clean Studio Header Branding
    auto header = getLocalBounds().reduced (16, 10).removeFromTop (36);

    g.setColour (Palette::textPrimary);
    g.setFont (juce::FontOptions (20.0f).withStyle ("Bold"));
    g.drawText ("ROOM HH-N16", header.removeFromLeft (180), juce::Justification::centredLeft, false);

    g.setColour (Palette::accentAmber.withAlpha (0.85f));
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    g.drawText ("TRUE-STEREO REVERB",
                header.removeFromLeft (200).translated (0, 2),
                juce::Justification::centredLeft, false);
}

void RoomHHN16AudioProcessorEditor::ScaledContentView::resized()
{
    auto area = getLocalBounds().reduced (14, 10);

    // Header row (Preset bar on right: < [Preset Selector] > [SAVE])
    auto headerRow = area.removeFromTop (36);
    auto presetBar = headerRow.removeFromRight (356).reduced (0, 4);
    owner_.prevPresetBtn_.setBounds (presetBar.removeFromLeft (28));
    presetBar.removeFromLeft (4);
    owner_.savePresetBtn_.setBounds (presetBar.removeFromRight (54));
    presetBar.removeFromRight (6);
    owner_.nextPresetBtn_.setBounds (presetBar.removeFromRight (28));
    presetBar.removeFromRight (4);
    owner_.presetMenuBtn_.setBounds (presetBar);

    area.removeFromTop (8);

    // Visualizer strip
    const int vizHeight = std::max (150, static_cast<int> (area.getHeight() * 0.34f));
    if (owner_.visualizer_ != nullptr)
        owner_.visualizer_->setBounds (area.removeFromTop (vizHeight));

    area.removeFromTop (10);

    // Exact 2x2 symmetrical grid (4 panels x 4 knobs = 8 top, 8 bottom)
    const int gap = 10;
    const int rowHeight = (area.getHeight() - gap) / 2;
    const int halfWidth = (area.getWidth() - gap) / 2;

    auto row1 = area.removeFromTop (rowHeight);
    area.removeFromTop (gap);
    auto row2 = area;

    owner_.spacePanel_.setBounds (row1.removeFromLeft (halfWidth));
    row1.removeFromLeft (gap);
    owner_.stereoPanel_.setBounds (row1);

    owner_.absorptionPanel_.setBounds (row2.removeFromLeft (halfWidth));
    row2.removeFromLeft (gap);
    owner_.filterModPanel_.setBounds (row2);
}

//==============================================================================
void RoomHHN16AudioProcessorEditor::updatePresetLabel()
{
    presetMenuBtn_.setButtonText (audioProcessor_.getPresetManager().getCurrentPresetName());
}

void RoomHHN16AudioProcessorEditor::selectPreset (int index)
{
    audioProcessor_.loadPresetByIndex (index);
    updatePresetLabel();
}

void RoomHHN16AudioProcessorEditor::openPresetFolder()
{
    const auto dir = PresetManager::getPresetsRootDirectory();
    dir.createDirectory();
   #if JUCE_LINUX
    dir.startAsProcess();
   #else
    dir.revealToUser();
   #endif
}

void RoomHHN16AudioProcessorEditor::showSavePresetDialog()
{
    auto& pm = audioProcessor_.getPresetManager();
    const auto defaultDir = pm.getSuggestedSaveDirectory();
    const auto currentName = pm.getCurrentPresetName();
    const auto suggestedFile = defaultDir.getChildFile (
        (currentName.isNotEmpty() ? currentName : juce::String ("New Preset")) + ".xml");

    fileChooser_ = std::make_unique<juce::FileChooser> (
        "Save Room HH-N16 Preset",
        suggestedFile,
        "*.xml");

    constexpr int chooserFlags = juce::FileBrowserComponent::saveMode
                               | juce::FileBrowserComponent::canSelectFiles
                               | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<RoomHHN16AudioProcessorEditor> safeThis (this);
    fileChooser_->launchAsync (chooserFlags, [safeThis] (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;

        const auto chosen = fc.getResult();
        if (chosen != juce::File())
        {
            safeThis->audioProcessor_.saveCurrentPresetToFile (chosen);
            safeThis->updatePresetLabel();
        }
    });
}

void RoomHHN16AudioProcessorEditor::showPresetMenu()
{
    auto& pm = audioProcessor_.getPresetManager();
    pm.rescan();

    static constexpr int kActionSaveAs         = 1;
    static constexpr int kActionOpenFolder     = 2;
    static constexpr int kActionRescan         = 3;
    static constexpr int kActionRestoreFactory = 4;
    static constexpr int kPresetIdBase         = 100;

    juce::PopupMenu menu;
    pm.populatePopupMenu (menu, kPresetIdBase);

    if (pm.getNumPresets() == 0)
        menu.addItem (-1, "(No XML presets found)", false, false);

    menu.addSeparator();
    menu.addItem (kActionSaveAs,         "Save Preset As...");
    menu.addItem (kActionOpenFolder,     "Open Preset Folder");
    menu.addItem (kActionRescan,         "Rescan Presets");
    menu.addItem (kActionRestoreFactory, "Restore Factory Presets");

    juce::Component::SafePointer<RoomHHN16AudioProcessorEditor> safeThis (this);
    auto options = juce::PopupMenu::Options()
        .withTargetComponent (&presetMenuBtn_)
        .withMinimumWidth (presetMenuBtn_.getWidth());

    menu.showMenuAsync (options, [safeThis] (int result)
    {
        if (safeThis == nullptr || result <= 0)
            return;

        if (result >= kPresetIdBase)
        {
            safeThis->selectPreset (result - kPresetIdBase);
        }
        else if (result == kActionSaveAs)
        {
            safeThis->showSavePresetDialog();
        }
        else if (result == kActionOpenFolder)
        {
            safeThis->openPresetFolder();
        }
        else if (result == kActionRescan)
        {
            safeThis->audioProcessor_.getPresetManager().rescan();
            safeThis->updatePresetLabel();
        }
        else if (result == kActionRestoreFactory)
        {
            safeThis->audioProcessor_.getPresetManager().restoreFactoryPresets();
            safeThis->updatePresetLabel();
        }
    });
}

//==============================================================================
RoomHHN16AudioProcessorEditor::RoomHHN16AudioProcessorEditor (RoomHHN16AudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor_ (p), content_ (*this)
{
    setLookAndFeel (&lookAndFeel_);

    auto& apvts = audioProcessor_.getAPVTS();

    // External XML preset selector (< [Preset Menu] > [SAVE])
    updatePresetLabel();
    presetMenuBtn_.setTooltip ("Browse XML presets (" + PresetManager::getPresetsRootDirectory().getFullPathName() + ")");
    presetMenuBtn_.onClick = [this] { showPresetMenu(); };

    prevPresetBtn_.setTooltip ("Previous preset");
    prevPresetBtn_.onClick = [this]
    {
        auto& pm = audioProcessor_.getPresetManager();
        const int count = pm.getNumPresets();
        if (count <= 0)
            return;
        const int cur = std::max (0, pm.getCurrentPresetIndex());
        const int nextIdx = (cur - 1 + count) % count;
        selectPreset (nextIdx);
    };

    nextPresetBtn_.setTooltip ("Next preset");
    nextPresetBtn_.onClick = [this]
    {
        auto& pm = audioProcessor_.getPresetManager();
        const int count = pm.getNumPresets();
        if (count <= 0)
            return;
        const int cur = pm.getCurrentPresetIndex();
        const int nextIdx = (cur + 1) % count;
        selectPreset (nextIdx);
    };

    savePresetBtn_.setTooltip ("Save current settings as XML preset");
    savePresetBtn_.onClick = [this] { showSavePresetDialog(); };

    content_.addAndMakeVisible (prevPresetBtn_);
    content_.addAndMakeVisible (presetMenuBtn_);
    content_.addAndMakeVisible (nextPresetBtn_);
    content_.addAndMakeVisible (savePresetBtn_);

    // ER Shape dropdown (12 True-Stereo 3D Image-Source geometries)
    for (int i = 0; i < static_cast<int> (dsp::ERShape::Count); ++i)
        erShapeBox_.addItem ("ER: " + juce::String (dsp::kERShapeNames[static_cast<size_t> (i)]), i + 1);

    erShapeBox_.setColour (juce::ComboBox::arrowColourId, Palette::accentTeal);
    erShapeAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, ParamIDs::erShape, erShapeBox_);

    // Mix Lock toggle button (keeps Mix fixed while auditioning presets)
    mixLockBtn_.setClickingTogglesState (true);
    mixLockBtn_.setToggleState (audioProcessor_.isMixLocked(), juce::dontSendNotification);
    mixLockBtn_.setTooltip ("Lock Mix when switching presets");
    mixLockBtn_.onClick = [this]
    {
        audioProcessor_.setMixLocked (mixLockBtn_.getToggleState());
    };

    // Dual-mode Visualizer + live meters
    visualizer_ = std::make_unique<ReverbVisualizer> (
        [this] { return audioProcessor_.getCurrentEngineParameters(); },
        [this]
        {
            ReverbVisualizer::MeterData m;
            m.levelL = audioProcessor_.getOutputLevelL();
            m.levelR = audioProcessor_.getOutputLevelR();
            m.correlation = audioProcessor_.getStereoCorrelation();
            m.sampleRate = audioProcessor_.getEngineSampleRate();
            return m;
        });
    content_.addAndMakeVisible (*visualizer_);

    // Row 1 Left — Space Panel (4 knobs)
    spacePanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::size,      "SIZE",      Palette::accentAmber));
    spacePanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::preDelay,  "PRE-DELAY", Palette::accentAmber));
    spacePanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::decay,     "DECAY",     Palette::accentAmber));
    spacePanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::diffusion, "DIFFUSION", Palette::accentAmber));

    // Row 1 Right — True-Stereo & Mix Panel (ER Shape dropdown + Mix Lock + 4 knobs)
    stereoPanel_.addHeaderAccessory (&erShapeBox_, 156);
    stereoPanel_.addHeaderAccessory (&mixLockBtn_, 48);
    stereoPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::crossfeed, "CROSSFEED", Palette::accentTeal));
    stereoPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::erLevel,   "ER / LATE", Palette::accentTeal));
    stereoPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::width,     "WIDTH",     Palette::accentTeal));
    stereoPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::mix,       "MIX",       Palette::accentAmber));

    // Row 2 Left — Absorption / RT60 Panel (4 knobs)
    absorptionPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::lowDecay,  "BASS MULT", Palette::accentCoral));
    absorptionPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::lowXover,  "LOW XO",    Palette::accentCoral));
    absorptionPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::highDecay, "TREBLE",    Palette::accentBlue));
    absorptionPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::highXover, "HIGH XO",   Palette::accentBlue));

    // Row 2 Right — Unified Input Filter | Modulation Panel (2 + 2 knobs)
    filterModPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::lowCut,   "LOW CUT",   Palette::accentCoral));
    filterModPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::highCut,  "HIGH CUT",  Palette::accentBlue));
    filterModPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::modRate,  "MOD RATE",  Palette::accentBlue));
    filterModPanel_.addKnob (std::make_unique<LabeledKnob> (apvts, ParamIDs::modDepth, "MOD DEPTH", Palette::accentBlue));

    content_.addAndMakeVisible (spacePanel_);
    content_.addAndMakeVisible (stereoPanel_);
    content_.addAndMakeVisible (absorptionPanel_);
    content_.addAndMakeVisible (filterModPanel_);
    content_.setBounds (0, 0, kBaseWidth, kBaseHeight);
    addAndMakeVisible (content_);

    // Proportional resizing (80% .. 200%, locked to native aspect ratio)
    setSize (kBaseWidth, kBaseHeight);
    setResizable (true, true);
    setResizeLimits (736, 452, 1840, 1130);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (static_cast<double> (kBaseWidth) / static_cast<double> (kBaseHeight));
}

RoomHHN16AudioProcessorEditor::~RoomHHN16AudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void RoomHHN16AudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Palette::background);
}

void RoomHHN16AudioProcessorEditor::resized()
{
    const float sx = static_cast<float> (getWidth())  / static_cast<float> (kBaseWidth);
    const float sy = static_cast<float> (getHeight()) / static_cast<float> (kBaseHeight);
    content_.setTransform (juce::AffineTransform::scale (sx, sy));
}
