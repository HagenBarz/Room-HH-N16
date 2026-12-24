/*
  ==============================================================================

    Room HH-N16 - True-Stereo Reverb Audio Processor

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "DSP/RoomHHN16Engine.h"
#include "Presets/PresetManager.h"
#include <atomic>
#include <vector>

class RoomHHN16AudioProcessor : public juce::AudioProcessor
{
public:
    RoomHHN16AudioProcessor();
    ~RoomHHN16AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    roomhhn16::PresetManager& getPresetManager() noexcept { return presetManager_; }
    roomhhn16::dsp::EngineParameters getCurrentEngineParameters() const noexcept;

    bool loadPresetByIndex (int index);
    bool saveCurrentPresetToFile (const juce::File& targetFile);

    float getOutputLevelL() const noexcept { return engine_.getOutputLevelL(); }
    float getOutputLevelR() const noexcept { return engine_.getOutputLevelR(); }
    float getStereoCorrelation() const noexcept { return engine_.getStereoCorrelation(); }
    double getEngineSampleRate() const noexcept { return engine_.getSampleRate(); }

    bool isMixLocked() const noexcept { return mixLocked_.load (std::memory_order_relaxed); }
    void setMixLocked (bool locked) noexcept { mixLocked_.store (locked, std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts_;
    roomhhn16::PresetManager presetManager_;
    roomhhn16::dsp::RoomHHN16Engine engine_;

    // Cached atomic parameter pointers (lock-free audio-thread reads)
    std::atomic<float>* sizeParam_      = nullptr;
    std::atomic<float>* preDelayParam_  = nullptr;
    std::atomic<float>* decayParam_     = nullptr;
    std::atomic<float>* diffusionParam_ = nullptr;

    std::atomic<float>* lowDecayParam_  = nullptr;
    std::atomic<float>* lowXoverParam_  = nullptr;
    std::atomic<float>* highDecayParam_ = nullptr;
    std::atomic<float>* highXoverParam_ = nullptr;

    std::atomic<float>* lowCutParam_    = nullptr;
    std::atomic<float>* highCutParam_   = nullptr;

    std::atomic<float>* modRateParam_   = nullptr;
    std::atomic<float>* modDepthParam_  = nullptr;

    std::atomic<float>* erShapeParam_   = nullptr;
    std::atomic<float>* crossfeedParam_ = nullptr;
    std::atomic<float>* erLevelParam_   = nullptr;
    std::atomic<float>* widthParam_     = nullptr;
    std::atomic<float>* mixParam_       = nullptr;

    std::atomic<int> currentProgram_ { 0 };
    std::atomic<bool> mixLocked_ { false };

    // Scratch buffers for mono-in/mono-out fallback without audio-thread allocations
    std::vector<float> scratchL_;
    std::vector<float> scratchR_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomHHN16AudioProcessor)
};
