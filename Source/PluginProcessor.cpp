/*
  ==============================================================================

    Room HH-N16 - True-Stereo Reverb Audio Processor

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

using namespace roomhhn16;

juce::AudioProcessorValueTreeState::ParameterLayout RoomHHN16AudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve (17);

    auto makeRange = [] (float minVal, float maxVal, float step, float skew = 1.0f)
    {
        return juce::NormalisableRange<float> (minVal, maxVal, step, skew);
    };

    // Space
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::size, 1 }, "Room Size",
        makeRange (5.0f, 45.0f, 0.1f, 0.72f), 15.5f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 1) + " m"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::preDelay, 1 }, "Pre-Delay",
        makeRange (0.0f, 250.0f, 0.1f, 0.55f), 10.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 1) + " ms"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::decay, 1 }, "Decay",
        makeRange (0.20f, 70.0f, 0.01f, 0.30f), 1.15f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                if (v >= 10.0f) return juce::String (v, 1) + " s";
                return juce::String (v, 2) + " s";
            })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::diffusion, 1 }, "Diffusion",
        makeRange (0.0f, 100.0f, 0.5f, 1.0f), 65.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; })));

    // Absorption / RT60
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::lowDecay, 1 }, "Bass Mult",
        makeRange (0.25f, 2.00f, 0.01f, 1.0f), 1.10f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 2) + "x"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::lowXover, 1 }, "Low Crossover",
        makeRange (80.0f, 800.0f, 1.0f, 0.5f), 240.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " Hz"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::highDecay, 1 }, "Treble Mult",
        makeRange (0.10f, 1.00f, 0.01f, 1.0f), 0.45f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 2) + "x"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::highXover, 1 }, "High Crossover",
        makeRange (1500.0f, 12000.0f, 10.0f, 0.5f), 4800.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v / 1000.0f, 2) + " kHz"; })));

    // Input Filter
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::lowCut, 1 }, "Low Cut",
        makeRange (20.0f, 500.0f, 1.0f, 0.45f), 45.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " Hz"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::highCut, 1 }, "High Cut",
        makeRange (1500.0f, 20000.0f, 10.0f, 0.45f), 15500.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                if (v >= 19950.0f) return juce::String ("OFF");
                return juce::String (v / 1000.0f, 1) + " kHz";
            })));

    // Modulation
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::modRate, 1 }, "Mod Rate",
        makeRange (0.05f, 2.00f, 0.01f, 0.6f), 0.30f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 2) + " Hz"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::modDepth, 1 }, "Mod Depth",
        makeRange (0.0f, 100.0f, 0.5f, 1.0f), 20.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; })));

    // True-Stereo & Mix
    juce::StringArray erChoices;
    for (const auto* name : dsp::kERShapeNames)
        erChoices.add (name);

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::erShape, 1 }, "ER Shape", erChoices,
        static_cast<int> (dsp::ERShape::StudioRoom)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::crossfeed, 1 }, "Crossfeed",
        makeRange (0.0f, 100.0f, 0.5f, 1.0f), 35.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::erLevel, 1 }, "ER / Late",
        makeRange (0.0f, 100.0f, 0.5f, 1.0f), 50.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int)
            {
                const int latePct = static_cast<int> (std::round (v));
                if (latePct <= 0)   return juce::String ("ER ONLY");
                if (latePct >= 100) return juce::String ("LATE ONLY");
                return juce::String (100 - latePct) + " / " + juce::String (latePct);
            })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::width, 1 }, "Stereo Width",
        makeRange (0.0f, 150.0f, 1.0f, 1.0f), 100.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; })));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::mix, 1 }, "Mix",
        makeRange (0.0f, 100.0f, 0.5f, 1.0f), 32.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; })));

    return { params.begin(), params.end() };
}

//==============================================================================
RoomHHN16AudioProcessor::RoomHHN16AudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
#else
    :
#endif
      apvts_ (*this, nullptr, "RoomHHN16State", createParameterLayout())
{
    sizeParam_      = apvts_.getRawParameterValue (ParamIDs::size);
    preDelayParam_  = apvts_.getRawParameterValue (ParamIDs::preDelay);
    decayParam_     = apvts_.getRawParameterValue (ParamIDs::decay);
    diffusionParam_ = apvts_.getRawParameterValue (ParamIDs::diffusion);

    lowDecayParam_  = apvts_.getRawParameterValue (ParamIDs::lowDecay);
    lowXoverParam_  = apvts_.getRawParameterValue (ParamIDs::lowXover);
    highDecayParam_ = apvts_.getRawParameterValue (ParamIDs::highDecay);
    highXoverParam_ = apvts_.getRawParameterValue (ParamIDs::highXover);

    lowCutParam_    = apvts_.getRawParameterValue (ParamIDs::lowCut);
    highCutParam_   = apvts_.getRawParameterValue (ParamIDs::highCut);

    modRateParam_   = apvts_.getRawParameterValue (ParamIDs::modRate);
    modDepthParam_  = apvts_.getRawParameterValue (ParamIDs::modDepth);

    erShapeParam_   = apvts_.getRawParameterValue (ParamIDs::erShape);
    crossfeedParam_ = apvts_.getRawParameterValue (ParamIDs::crossfeed);
    erLevelParam_   = apvts_.getRawParameterValue (ParamIDs::erLevel);
    widthParam_     = apvts_.getRawParameterValue (ParamIDs::width);
    mixParam_       = apvts_.getRawParameterValue (ParamIDs::mix);

    // Initialize external XML preset store (~/.config/Haba the Jut/Room HH-N16/Presets)
    presetManager_.initialize();
    currentProgram_.store (std::max (0, presetManager_.getCurrentPresetIndex()), std::memory_order_relaxed);
}

RoomHHN16AudioProcessor::~RoomHHN16AudioProcessor() = default;

dsp::EngineParameters RoomHHN16AudioProcessor::getCurrentEngineParameters() const noexcept
{
    dsp::EngineParameters p;
    p.roomSizeMeters = sizeParam_->load (std::memory_order_relaxed);
    p.preDelayMs     = preDelayParam_->load (std::memory_order_relaxed);
    p.decaySec       = decayParam_->load (std::memory_order_relaxed);
    p.diffusion      = diffusionParam_->load (std::memory_order_relaxed) * 0.01f;

    p.lowDecayMult   = lowDecayParam_->load (std::memory_order_relaxed);
    p.lowXoverHz     = lowXoverParam_->load (std::memory_order_relaxed);
    p.highDecayMult  = highDecayParam_->load (std::memory_order_relaxed);
    p.highXoverHz    = highXoverParam_->load (std::memory_order_relaxed);

    p.lowCutHz       = lowCutParam_->load (std::memory_order_relaxed);
    p.highCutHz      = highCutParam_->load (std::memory_order_relaxed);

    p.modRateHz      = modRateParam_->load (std::memory_order_relaxed);
    p.modDepth       = modDepthParam_->load (std::memory_order_relaxed) * 0.01f;

    const int erIdx  = static_cast<int> (std::round (erShapeParam_->load (std::memory_order_relaxed)));
    p.erShape        = static_cast<dsp::ERShape> (
        std::clamp (erIdx, 0, static_cast<int> (dsp::ERShape::Count) - 1));
    p.crossfeed      = crossfeedParam_->load (std::memory_order_relaxed) * 0.01f;
    p.erLevel        = erLevelParam_->load (std::memory_order_relaxed) * 0.01f;
    p.width          = widthParam_->load (std::memory_order_relaxed) * 0.01f;
    p.mix            = mixParam_->load (std::memory_order_relaxed) * 0.01f;
    return p;
}

//==============================================================================
const juce::String RoomHHN16AudioProcessor::getName() const { return JucePlugin_Name; }

bool RoomHHN16AudioProcessor::acceptsMidi() const { return false; }
bool RoomHHN16AudioProcessor::producesMidi() const { return false; }
bool RoomHHN16AudioProcessor::isMidiEffect() const { return false; }

double RoomHHN16AudioProcessor::getTailLengthSeconds() const
{
    const auto p = getCurrentEngineParameters();
    return static_cast<double> (p.decaySec * std::max (1.0f, p.lowDecayMult)
                              + p.preDelayMs * 0.001f + 0.25f);
}

int RoomHHN16AudioProcessor::getNumPrograms()
{
    return std::max (1, presetManager_.getNumPresets());
}

int RoomHHN16AudioProcessor::getCurrentProgram()
{
    return currentProgram_.load (std::memory_order_relaxed);
}

bool RoomHHN16AudioProcessor::loadPresetByIndex (int index)
{
    const bool ok = presetManager_.loadPresetByIndex (apvts_, index, mixLocked_.load (std::memory_order_relaxed));
    const int idx = presetManager_.getCurrentPresetIndex();
    if (idx >= 0)
        currentProgram_.store (idx, std::memory_order_relaxed);
    return ok;
}

bool RoomHHN16AudioProcessor::saveCurrentPresetToFile (const juce::File& targetFile)
{
    const bool ok = presetManager_.savePresetToFile (apvts_, targetFile);
    const int idx = presetManager_.getCurrentPresetIndex();
    if (idx >= 0)
        currentProgram_.store (idx, std::memory_order_relaxed);
    return ok;
}

void RoomHHN16AudioProcessor::setCurrentProgram (int index)
{
    loadPresetByIndex (index);
}

const juce::String RoomHHN16AudioProcessor::getProgramName (int index)
{
    return presetManager_.getPresetDisplayPath (index);
}

void RoomHHN16AudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void RoomHHN16AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto safeBlock = static_cast<size_t> (std::max (samplesPerBlock, 64));
    scratchL_.assign (safeBlock, 0.0f);
    scratchR_.assign (safeBlock, 0.0f);

    engine_.prepare (sampleRate, samplesPerBlock);
    engine_.applyParameters (getCurrentEngineParameters(), true);
}

void RoomHHN16AudioProcessor::releaseResources()
{
    engine_.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool RoomHHN16AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& inSet  = layouts.getMainInputChannelSet();
    const auto& outSet = layouts.getMainOutputChannelSet();

    if (outSet == juce::AudioChannelSet::stereo())
        return (inSet == juce::AudioChannelSet::stereo() || inSet == juce::AudioChannelSet::mono());

    if (outSet == juce::AudioChannelSet::mono())
        return (inSet == juce::AudioChannelSet::mono());

    return false;
}
#endif

void RoomHHN16AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples <= 0 || totalNumOutputChannels <= 0)
        return;

    const auto params = getCurrentEngineParameters();

    if (totalNumOutputChannels >= 2)
    {
        if (totalNumInputChannels == 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

        for (int ch = 2; ch < totalNumOutputChannels; ++ch)
            buffer.clear (ch, 0, numSamples);

        engine_.processBlock (buffer.getWritePointer (0),
                              buffer.getWritePointer (1),
                              numSamples,
                              params);
    }
    else
    {
        auto* mono = buffer.getWritePointer (0);
        const int chunkCap = static_cast<int> (std::max<size_t> (1, scratchL_.size()));

        for (int offset = 0; offset < numSamples; offset += chunkCap)
        {
            const int n = std::min (chunkCap, numSamples - offset);
            std::copy_n (mono + offset, n, scratchL_.data());
            std::copy_n (mono + offset, n, scratchR_.data());

            engine_.processBlock (scratchL_.data(), scratchR_.data(), n, params);

            for (int i = 0; i < n; ++i)
                mono[offset + i] = 0.5f * (scratchL_[static_cast<size_t> (i)] + scratchR_[static_cast<size_t> (i)]);
        }
    }
}

//==============================================================================
bool RoomHHN16AudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* RoomHHN16AudioProcessor::createEditor()
{
    return new RoomHHN16AudioProcessorEditor (*this);
}

//==============================================================================
void RoomHHN16AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    state.setProperty ("currentProgram", currentProgram_.load (std::memory_order_relaxed), nullptr);
    state.setProperty ("currentPresetPath", presetManager_.getCurrentPresetRelativePath(), nullptr);
    state.setProperty ("mixLocked", mixLocked_.load (std::memory_order_relaxed), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RoomHHN16AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts_.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const int prog = static_cast<int> (tree.getProperty ("currentProgram", 0));
            const juce::String presetPath = tree.getProperty ("currentPresetPath", juce::String()).toString();
            presetManager_.setCurrentPresetByRelativePath (presetPath, prog);
            currentProgram_.store (std::max (0, presetManager_.getCurrentPresetIndex()),
                                   std::memory_order_relaxed);
            mixLocked_.store (static_cast<bool> (tree.getProperty ("mixLocked", false)),
                              std::memory_order_relaxed);
            apvts_.replaceState (tree);
        }
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RoomHHN16AudioProcessor();
}
