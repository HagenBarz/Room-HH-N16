#pragma once

#include <JuceHeader.h>
#include "../DSP/RoomHHN16Engine.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace roomhhn16
{

namespace ParamIDs
{
    // Space
    inline constexpr const char* size       = "size";
    inline constexpr const char* preDelay   = "preDelay";
    inline constexpr const char* decay      = "decay";
    inline constexpr const char* diffusion  = "diffusion";

    // Absorption / RT60
    inline constexpr const char* lowDecay   = "lowDecay";
    inline constexpr const char* lowXover   = "lowXover";
    inline constexpr const char* highDecay  = "highDecay";
    inline constexpr const char* highXover  = "highXover";

    // Input Filter
    inline constexpr const char* lowCut     = "lowCut";
    inline constexpr const char* highCut    = "highCut";

    // Modulation
    inline constexpr const char* modRate    = "modRate";
    inline constexpr const char* modDepth   = "modDepth";

    // True-Stereo & Mix
    inline constexpr const char* erShape    = "erShape";
    inline constexpr const char* crossfeed  = "crossfeed";
    inline constexpr const char* erLevel    = "erLevel";
    inline constexpr const char* width      = "width";
    inline constexpr const char* mix        = "mix";

    inline constexpr std::array<const char*, 17> kAll = {
        size, preDelay, decay, diffusion,
        lowDecay, lowXover, highDecay, highXover,
        lowCut, highCut,
        modRate, modDepth,
        erShape, crossfeed, erLevel, width, mix
    };
}

struct FactoryPreset
{
    const char* category;
    const char* name;
    dsp::EngineParameters params;
};

/**
 * External XML Preset Manager for Room HH-N16.
 *
 * Storage location (XDG-compliant via JUCE userApplicationDataDirectory):
 *   Linux:   ~/.config/Haba the Jut/Room HH-N16/Presets/
 *   macOS:   ~/Library/Application Support/Haba the Jut/Room HH-N16/Presets/
 *   Windows: %APPDATA%\Haba the Jut\Room HH-N16\Presets\
 *
 * On first launch (when Presets/ does not exist or contains no valid XML presets),
 * all 28 curated factory presets are automatically exported as readable XML files
 * into category subfolders, plus an empty User/ folder for custom presets.
 *
 * All subsequent preset discovery is purely filesystem-driven (arbitrary subfolder
 * nesting -> recursive PopupMenu submenus). Strictly message/non-audio-thread only.
 */
class PresetManager
{
public:
    static constexpr size_t kNumFactoryPresets = 28;
    static constexpr const char* kXmlRootTag   = "RoomHHN16Preset";
    static constexpr const char* kPluginTitle  = "Room HH-N16";
    static constexpr const char* kCompanyDir   = "Haba the Jut";
    static constexpr const char* kPluginDir    = "Room HH-N16";
    static constexpr const char* kPresetsDir   = "Presets";
    static constexpr int kFormatVersion        = 1;

    struct PresetEntry
    {
        juce::File file;
        juce::String name;         // Filename without ".xml"
        juce::String relativePath; // e.g. "Rooms & Booths/Studio Wood Room"
    };

    struct FolderNode
    {
        juce::String name;
        std::vector<FolderNode> subFolders;
        std::vector<int> presetIndices; // Indices into flat `presets_` list
    };

    static juce::File getPluginDataDirectory()
    {
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile (kCompanyDir)
                   .getChildFile (kPluginDir);
    }

    static juce::File getPresetsRootDirectory()
    {
        return getPluginDataDirectory().getChildFile (kPresetsDir);
    }

    static juce::File getUserPresetsDirectory()
    {
        return getPresetsRootDirectory().getChildFile ("User");
    }

    static const std::array<FactoryPreset, kNumFactoryPresets>& getFactoryPresets() noexcept
    {
        using dsp::ERShape;

        // EngineParameters order:
        // { roomSizeMeters, preDelayMs, decaySec, diffusion,
        //   lowDecayMult, lowXoverHz, highDecayMult, highXoverHz,
        //   lowCutHz, highCutHz,
        //   modRateHz, modDepth,
        //   erShape, crossfeed, erLate (0.0=ER ONLY .. 1.0=LATE ONLY), width, mix }
        static const std::array<FactoryPreset, kNumFactoryPresets> presets = {{
            // ==================== Rooms & Booths ====================
            {
                "Rooms & Booths", "Studio Wood Room",
                { 15.5f, 10.0f, 1.15f, 0.65f,
                  1.10f, 240.0f, 0.45f, 4800.0f,
                  45.0f, 15500.0f,
                  0.30f, 0.20f,
                  ERShape::StudioRoom, 0.35f, 0.46f, 1.00f, 0.30f }
            },
            {
                "Rooms & Booths", "Intimate Vocal Booth",
                { 8.5f, 4.0f, 0.52f, 0.55f,
                  0.85f, 220.0f, 0.35f, 4200.0f,
                  95.0f, 12500.0f,
                  0.25f, 0.14f,
                  ERShape::CloseBooth, 0.22f, 0.32f, 0.90f, 0.26f }
            },
            {
                "Rooms & Booths", "Intimate Jazz Club",
                { 14.0f, 8.0f, 1.05f, 0.60f,
                  1.15f, 230.0f, 0.38f, 4000.0f,
                  50.0f, 11800.0f,
                  0.26f, 0.18f,
                  ERShape::JazzClub, 0.36f, 0.42f, 1.04f, 0.30f }
            },
            {
                "Rooms & Booths", "Small Live Room",
                { 12.0f, 7.0f, 0.78f, 0.58f,
                  0.95f, 210.0f, 0.55f, 5400.0f,
                  60.0f, 16500.0f,
                  0.28f, 0.15f,
                  ERShape::StudioRoom, 0.30f, 0.38f, 1.02f, 0.28f }
            },
            {
                "Rooms & Booths", "Tight Drum Room",
                { 13.0f, 6.0f, 0.85f, 0.42f,
                  0.90f, 190.0f, 0.66f, 5800.0f,
                  65.0f, 14000.0f,
                  0.20f, 0.10f,
                  ERShape::WideStage, 0.28f, 0.34f, 1.06f, 0.30f }
            },
            {
                "Rooms & Booths", "Tiled Stairwell",
                { 9.0f, 4.0f, 1.10f, 0.25f,
                  0.78f, 280.0f, 0.90f, 8000.0f,
                  130.0f, 18500.0f,
                  0.16f, 0.08f,
                  ERShape::TiledRoom, 0.44f, 0.28f, 1.02f, 0.32f }
            },

            // ==================== Chambers & Plates ====================
            {
                "Chambers & Plates", "Warm Analog Chamber",
                { 19.0f, 16.0f, 1.85f, 0.78f,
                  1.25f, 260.0f, 0.42f, 4400.0f,
                  55.0f, 12000.0f,
                  0.35f, 0.25f,
                  ERShape::EchoChamber, 0.42f, 0.54f, 1.05f, 0.32f }
            },
            {
                "Chambers & Plates", "Bright Studio Chamber",
                { 17.5f, 12.0f, 1.60f, 0.74f,
                  0.92f, 230.0f, 0.72f, 6200.0f,
                  90.0f, 17500.0f,
                  0.40f, 0.22f,
                  ERShape::EchoChamber, 0.48f, 0.50f, 1.08f, 0.30f }
            },
            {
                "Chambers & Plates", "True-Stereo Gold Plate",
                { 14.0f, 8.0f, 2.10f, 0.95f,
                  0.70f, 260.0f, 0.78f, 6500.0f,
                  130.0f, 15000.0f,
                  0.55f, 0.40f,
                  ERShape::EchoChamber, 0.65f, 0.92f, 1.15f, 0.30f }
            },
            {
                "Chambers & Plates", "Dark Vintage Plate",
                { 15.0f, 15.0f, 2.45f, 0.92f,
                  0.85f, 280.0f, 0.34f, 3400.0f,
                  160.0f, 8200.0f,
                  0.45f, 0.38f,
                  ERShape::StudioRoom, 0.60f, 0.90f, 1.05f, 0.32f }
            },
            {
                "Chambers & Plates", "Vocal Silk Plate",
                { 16.0f, 24.0f, 1.95f, 0.94f,
                  0.75f, 240.0f, 0.62f, 5600.0f,
                  180.0f, 11500.0f,
                  0.50f, 0.36f,
                  ERShape::CloseBooth, 0.55f, 0.85f, 1.12f, 0.28f }
            },

            // ==================== Halls & Spaces ====================
            {
                "Halls & Spaces", "Film Scoring Stage",
                { 27.5f, 18.0f, 2.15f, 0.78f,
                  1.15f, 230.0f, 0.54f, 5200.0f,
                  35.0f, 15500.0f,
                  0.32f, 0.22f,
                  ERShape::ScoringStage, 0.48f, 0.48f, 1.12f, 0.34f }
            },
            {
                "Halls & Spaces", "Classic Concert Hall",
                { 30.0f, 28.0f, 2.65f, 0.82f,
                  1.20f, 250.0f, 0.50f, 5000.0f,
                  35.0f, 14500.0f,
                  0.38f, 0.28f,
                  ERShape::ShoeboxHall, 0.55f, 0.58f, 1.12f, 0.34f }
            },
            {
                "Halls & Spaces", "Symphonic Shoebox",
                { 34.0f, 34.0f, 3.10f, 0.85f,
                  1.28f, 270.0f, 0.44f, 4400.0f,
                  30.0f, 13000.0f,
                  0.32f, 0.24f,
                  ERShape::ShoeboxHall, 0.62f, 0.52f, 1.16f, 0.36f }
            },
            {
                "Halls & Spaces", "Opera House",
                { 26.0f, 22.0f, 1.75f, 0.76f,
                  1.08f, 230.0f, 0.48f, 4600.0f,
                  40.0f, 14000.0f,
                  0.34f, 0.22f,
                  ERShape::WideStage, 0.46f, 0.50f, 1.08f, 0.32f }
            },
            {
                "Halls & Spaces", "Grand Cathedral",
                { 41.0f, 42.0f, 7.50f, 0.90f,
                  1.35f, 300.0f, 0.32f, 3400.0f,
                  35.0f, 10500.0f,
                  0.32f, 0.35f,
                  ERShape::CathedralNave, 0.72f, 0.66f, 1.18f, 0.38f }
            },
            {
                "Halls & Spaces", "Stone Abbey",
                { 37.0f, 32.0f, 5.20f, 0.80f,
                  1.18f, 280.0f, 0.38f, 3800.0f,
                  50.0f, 11800.0f,
                  0.28f, 0.28f,
                  ERShape::CathedralNave, 0.64f, 0.58f, 1.12f, 0.36f }
            },
            {
                "Halls & Spaces", "Open Stone Courtyard",
                { 28.0f, 12.0f, 1.90f, 0.45f,
                  0.80f, 240.0f, 0.46f, 4600.0f,
                  70.0f, 14000.0f,
                  0.22f, 0.12f,
                  ERShape::OpenCourtyard, 0.38f, 0.34f, 1.15f, 0.34f }
            },

            // ==================== Instruments & Vocals ====================
            {
                "Instruments & Vocals", "Lead Vocal Air",
                { 17.0f, 32.0f, 1.65f, 0.84f,
                  0.78f, 260.0f, 0.68f, 6400.0f,
                  220.0f, 11000.0f,
                  0.44f, 0.32f,
                  ERShape::StudioRoom, 0.48f, 0.66f, 1.10f, 0.26f }
            },
            {
                "Instruments & Vocals", "Snare Smash Room",
                { 18.5f, 14.0f, 1.45f, 0.52f,
                  0.82f, 220.0f, 0.62f, 5200.0f,
                  125.0f, 11500.0f,
                  0.26f, 0.16f,
                  ERShape::BackwallSlap, 0.52f, 0.40f, 1.14f, 0.32f }
            },
            {
                "Instruments & Vocals", "Acoustic Guitar Space",
                { 14.5f, 14.0f, 1.25f, 0.70f,
                  0.92f, 240.0f, 0.52f, 5000.0f,
                  110.0f, 13500.0f,
                  0.32f, 0.22f,
                  ERShape::JazzClub, 0.34f, 0.46f, 1.04f, 0.28f }
            },
            {
                "Instruments & Vocals", "Piano Recital Hall",
                { 24.5f, 20.0f, 2.20f, 0.80f,
                  1.12f, 220.0f, 0.48f, 4800.0f,
                  35.0f, 15000.0f,
                  0.30f, 0.20f,
                  ERShape::ShoeboxHall, 0.45f, 0.54f, 1.08f, 0.32f }
            },
            {
                "Instruments & Vocals", "Strings Lush Stage",
                { 31.5f, 26.0f, 2.95f, 0.88f,
                  1.16f, 240.0f, 0.54f, 5400.0f,
                  60.0f, 13500.0f,
                  0.42f, 0.34f,
                  ERShape::ScoringStage, 0.64f, 0.64f, 1.20f, 0.36f }
            },

            // ==================== Creative & Ambient ====================
            {
                "Creative & Ambient", "Concrete Parking Garage",
                { 26.0f, 10.0f, 3.80f, 0.38f,
                  1.22f, 260.0f, 0.74f, 6200.0f,
                  75.0f, 14500.0f,
                  0.20f, 0.14f,
                  ERShape::ConcreteGarage, 0.54f, 0.42f, 1.14f, 0.38f }
            },
            {
                "Creative & Ambient", "Lush Ambient Bloom",
                { 43.0f, 55.0f, 18.00f, 0.94f,
                  1.10f, 240.0f, 0.56f, 4800.0f,
                  80.0f, 11500.0f,
                  0.48f, 0.65f,
                  ERShape::CathedralNave, 0.85f, 0.78f, 1.30f, 0.44f }
            },
            {
                "Creative & Ambient", "Wide True-Stereo Cloud",
                { 38.0f, 40.0f, 14.00f, 0.96f,
                  1.00f, 250.0f, 0.68f, 6000.0f,
                  120.0f, 13000.0f,
                  0.62f, 0.72f,
                  ERShape::WideStage, 0.25f, 0.82f, 1.40f, 0.42f }
            },
            {
                "Creative & Ambient", "Pure ER Stage",
                { 18.0f, 2.0f, 1.00f, 0.35f,
                  1.00f, 240.0f, 0.45f, 4500.0f,
                  55.0f, 16000.0f,
                  0.15f, 0.00f,
                  ERShape::WideStage, 0.30f, 0.00f, 1.12f, 0.38f }
            },
            {
                "Creative & Ambient", "Infinite Stone Drift",
                { 45.0f, 70.0f, 45.00f, 0.95f,
                  1.15f, 260.0f, 0.48f, 4200.0f,
                  85.0f, 9500.0f,
                  0.36f, 0.80f,
                  ERShape::CathedralNave, 0.90f, 0.84f, 1.35f, 0.46f }
            }
        }};
        return presets;
    }

    /**
     * Initializes the external preset directory: auto-seeds the 28 factory XML
     * files on first run (when the Presets folder is missing or empty) and scans.
     */
    void initialize()
    {
        std::lock_guard<std::mutex> lock (mutex_);

        const auto rootDir = getPresetsRootDirectory();
        const bool hadRoot = rootDir.isDirectory();

        rootDir.createDirectory();
        getUserPresetsDirectory().createDirectory();

        rescanLocked();

        if (! hadRoot || presets_.empty())
        {
            writeFactoryPresetsLocked();
            rescanLocked();
        }

        // Default selection: "Rooms & Booths/Studio Wood Room" if present, else index 0
        if (! presets_.empty())
        {
            int defIdx = findIndexByRelativePathLocked ("Rooms & Booths/Studio Wood Room");
            if (defIdx < 0)
                defIdx = 0;
            currentIndex_ = defIdx;
            currentRelativePath_ = presets_[static_cast<size_t> (defIdx)].relativePath;
        }
    }

    /**
     * Re-writes all 28 factory XML presets without touching user files, then rescans.
     */
    void restoreFactoryPresets()
    {
        std::lock_guard<std::mutex> lock (mutex_);
        getPresetsRootDirectory().createDirectory();
        getUserPresetsDirectory().createDirectory();
        writeFactoryPresetsLocked();
        rescanLocked();
    }

    /**
     * Rescans the external XML presets directory recursively.
     */
    void rescan()
    {
        std::lock_guard<std::mutex> lock (mutex_);
        rescanLocked();
    }

    int getNumPresets() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return static_cast<int> (presets_.size());
    }

    int getCurrentPresetIndex() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return currentIndex_;
    }

    juce::String getCurrentPresetName() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (currentIndex_ >= 0 && currentIndex_ < static_cast<int> (presets_.size()))
            return presets_[static_cast<size_t> (currentIndex_)].name;
        if (currentRelativePath_.isNotEmpty())
            return currentRelativePath_.fromLastOccurrenceOf ("/", false, false);
        return "Init";
    }

    juce::String getCurrentPresetRelativePath() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return currentRelativePath_;
    }

    juce::File getCurrentPresetFile() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (currentIndex_ >= 0 && currentIndex_ < static_cast<int> (presets_.size()))
            return presets_[static_cast<size_t> (currentIndex_)].file;
        return {};
    }

    juce::String getPresetDisplayPath (int index) const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (index < 0 || index >= static_cast<int> (presets_.size()))
            return "Init";
        return presets_[static_cast<size_t> (index)].relativePath.replace ("/", " / ");
    }

    /**
     * Selects a preset by relative path (used when restoring DAW project state,
     * without overwriting the DAW's saved parameter values).
     */
    void setCurrentPresetByRelativePath (const juce::String& relPath, int fallbackIndex = 0)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (relPath.isNotEmpty())
        {
            const int found = findIndexByRelativePathLocked (relPath);
            if (found >= 0)
            {
                currentIndex_ = found;
                currentRelativePath_ = presets_[static_cast<size_t> (found)].relativePath;
                return;
            }
            currentIndex_ = -1;
            currentRelativePath_ = relPath;
            return;
        }

        if (! presets_.empty())
        {
            const int clamped = std::clamp (fallbackIndex, 0, static_cast<int> (presets_.size()) - 1);
            currentIndex_ = clamped;
            currentRelativePath_ = presets_[static_cast<size_t> (clamped)].relativePath;
        }
    }

    /**
     * Loads the preset at `index` from its XML file into `apvts`.
     */
    bool loadPresetByIndex (juce::AudioProcessorValueTreeState& apvts,
                            int index,
                            bool preserveMix = false)
    {
        juce::File file;
        juce::String relPath;
        {
            std::lock_guard<std::mutex> lock (mutex_);
            if (presets_.empty())
                return false;
            const int clamped = std::clamp (index, 0, static_cast<int> (presets_.size()) - 1);
            file = presets_[static_cast<size_t> (clamped)].file;
            relPath = presets_[static_cast<size_t> (clamped)].relativePath;
            currentIndex_ = clamped;
            currentRelativePath_ = relPath;
        }

        return loadPresetFromFile (apvts, file, preserveMix);
    }

    /**
     * Loads a preset XML file into `apvts`. Missing parameters gracefully fall back
     * to their defaults (unless `preserveMix` is true for `mix`).
     */
    bool loadPresetFromFile (juce::AudioProcessorValueTreeState& apvts,
                             const juce::File& file,
                             bool preserveMix = false)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName (kXmlRootTag))
            return false;

        std::map<juce::String, float> loadedValues;
        for (auto* child : xml->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = child->getStringAttribute ("id");
            if (id.isNotEmpty() && child->hasAttribute ("value"))
                loadedValues[id] = static_cast<float> (child->getDoubleAttribute ("value"));
        }

        for (const char* paramID : ParamIDs::kAll)
        {
            if (preserveMix && std::strcmp (paramID, ParamIDs::mix) == 0)
                continue;

            auto* param = apvts.getParameter (paramID);
            if (param == nullptr)
                continue;

            const auto it = loadedValues.find (juce::String (paramID));
            if (it != loadedValues.end())
                param->setValueNotifyingHost (param->convertTo0to1 (it->second));
            else
                param->setValueNotifyingHost (param->getDefaultValue());
        }

        {
            std::lock_guard<std::mutex> lock (mutex_);
            const int idx = findIndexByFileLocked (file);
            if (idx >= 0)
            {
                currentIndex_ = idx;
                currentRelativePath_ = presets_[static_cast<size_t> (idx)].relativePath;
            }
            else
            {
                currentIndex_ = -1;
                currentRelativePath_ = makeRelativePath (file);
            }
        }
        return true;
    }

    /**
     * Saves the current APVTS parameter values to a human-readable XML preset file,
     * rescans the preset tree, and selects the newly saved preset.
     */
    bool savePresetToFile (const juce::AudioProcessorValueTreeState& apvts,
                           const juce::File& targetFile)
    {
        auto file = targetFile;
        if (! file.hasFileExtension (".xml"))
            file = file.withFileExtension (".xml");

        file.getParentDirectory().createDirectory();

        auto xml = std::make_unique<juce::XmlElement> (kXmlRootTag);
        xml->setAttribute ("formatVersion", kFormatVersion);
        xml->setAttribute ("plugin", kPluginTitle);

        for (const char* paramID : ParamIDs::kAll)
        {
            if (auto* rawPtr = apvts.getRawParameterValue (paramID))
            {
                const float rawVal = rawPtr->load (std::memory_order_relaxed);
                auto* pElem = xml->createNewChildElement ("PARAM");
                pElem->setAttribute ("id", paramID);
                pElem->setAttribute ("value", formatFloat (rawVal));

                if (std::strcmp (paramID, ParamIDs::erShape) == 0)
                {
                    const int erIdx = std::clamp (static_cast<int> (std::round (rawVal)),
                                                  0, static_cast<int> (dsp::ERShape::Count) - 1);
                    pElem->setAttribute ("label", dsp::kERShapeNames[static_cast<size_t> (erIdx)]);
                }
            }
        }

        if (! xml->writeTo (file))
            return false;

        std::lock_guard<std::mutex> lock (mutex_);
        rescanLocked();
        const int idx = findIndexByFileLocked (file);
        if (idx >= 0)
        {
            currentIndex_ = idx;
            currentRelativePath_ = presets_[static_cast<size_t> (idx)].relativePath;
        }
        else
        {
            currentIndex_ = -1;
            currentRelativePath_ = file.getFileNameWithoutExtension();
        }
        return true;
    }

    /**
     * Populates a juce::PopupMenu recursively from the filesystem folder tree.
     * Preset items receive item IDs in [presetIdBase, presetIdBase + numPresets - 1].
     */
    void populatePopupMenu (juce::PopupMenu& menu, int presetIdBase = 1) const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        populateMenuRecursive (menu, rootNode_, presetIdBase);
    }

    /**
     * Suggests a safe default folder for the Save dialog:
     * keeps User/ as default when editing a factory preset so factory files
     * are not overwritten accidentally, or uses the current custom folder.
     */
    juce::File getSuggestedSaveDirectory() const
    {
        const auto userDir = getUserPresetsDirectory();
        userDir.createDirectory();

        std::lock_guard<std::mutex> lock (mutex_);
        if (currentIndex_ >= 0 && currentIndex_ < static_cast<int> (presets_.size()))
        {
            const auto parent = presets_[static_cast<size_t> (currentIndex_)].file.getParentDirectory();
            if (parent.isDirectory() && ! isFactoryCategoryName (parent.getFileName()))
                return parent;
        }
        return userDir;
    }

private:
    static bool isFactoryCategoryName (const juce::String& folderName)
    {
        static const juce::StringArray kFactoryCats {
            "Rooms & Booths",
            "Chambers & Plates",
            "Halls & Spaces",
            "Instruments & Vocals",
            "Creative & Ambient"
        };
        return kFactoryCats.contains (folderName, true);
    }

    static juce::String formatFloat (float v)
    {
        if (std::abs (v - std::round (v)) < 1.0e-4f)
            return juce::String (v, 1);
        return juce::String (v, 3).trimCharactersAtEnd ("0");
    }

    static juce::String makeRelativePath (const juce::File& file)
    {
        const auto root = getPresetsRootDirectory();
        if (file.isAChildOf (root))
        {
            auto rel = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
            if (rel.endsWithIgnoreCase (".xml"))
                rel = rel.dropLastCharacters (4);
            return rel;
        }
        return file.getFileNameWithoutExtension();
    }

    static bool isValidPresetXmlFile (const juce::File& file)
    {
        if (! file.existsAsFile() || ! file.hasFileExtension (".xml"))
            return false;

        // Fast header peek (avoids full XML parse during directory scans)
        juce::FileInputStream in (file);
        if (! in.openedOk())
            return false;

        char header[256] {};
        const int bytesRead = in.read (header, static_cast<int> (sizeof (header) - 1));
        if (bytesRead <= 0)
            return false;

        return juce::String::fromUTF8 (header, bytesRead).contains (kXmlRootTag);
    }

    static std::unique_ptr<juce::XmlElement> buildXmlFromFactoryPreset (const FactoryPreset& fp)
    {
        const auto& p = fp.params;
        auto xml = std::make_unique<juce::XmlElement> (kXmlRootTag);
        xml->setAttribute ("formatVersion", kFormatVersion);
        xml->setAttribute ("plugin", kPluginTitle);

        auto addParam = [&xml] (const char* id, float val, const char* label = nullptr)
        {
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", id);
            e->setAttribute ("value", formatFloat (val));
            if (label != nullptr)
                e->setAttribute ("label", label);
        };

        addParam (ParamIDs::size,      p.roomSizeMeters);
        addParam (ParamIDs::preDelay,  p.preDelayMs);
        addParam (ParamIDs::decay,     p.decaySec);
        addParam (ParamIDs::diffusion, p.diffusion * 100.0f);

        addParam (ParamIDs::lowDecay,  p.lowDecayMult);
        addParam (ParamIDs::lowXover,  p.lowXoverHz);
        addParam (ParamIDs::highDecay, p.highDecayMult);
        addParam (ParamIDs::highXover, p.highXoverHz);

        addParam (ParamIDs::lowCut,    p.lowCutHz);
        addParam (ParamIDs::highCut,   p.highCutHz);

        addParam (ParamIDs::modRate,   p.modRateHz);
        addParam (ParamIDs::modDepth,  p.modDepth * 100.0f);

        const int erIdx = static_cast<int> (p.erShape);
        addParam (ParamIDs::erShape,   static_cast<float> (erIdx),
                  dsp::kERShapeNames[static_cast<size_t> (erIdx)]);
        addParam (ParamIDs::crossfeed, p.crossfeed * 100.0f);
        addParam (ParamIDs::erLevel,   p.erLevel * 100.0f);
        addParam (ParamIDs::width,     p.width * 100.0f);
        addParam (ParamIDs::mix,       p.mix * 100.0f);

        return xml;
    }

    void writeFactoryPresetsLocked()
    {
        const auto root = getPresetsRootDirectory();
        for (const auto& fp : getFactoryPresets())
        {
            const auto catDir = root.getChildFile (fp.category);
            catDir.createDirectory();
            const auto file = catDir.getChildFile (juce::String (fp.name) + ".xml");
            if (auto xml = buildXmlFromFactoryPreset (fp))
                xml->writeTo (file);
        }
    }

    void rescanLocked()
    {
        const juce::String prevRelPath = currentRelativePath_;

        presets_.clear();
        rootNode_ = FolderNode {};
        rootNode_.name = kPresetsDir;

        const auto root = getPresetsRootDirectory();
        if (root.isDirectory())
            scanDirectoryRecursiveLocked (root, rootNode_, 0);

        if (prevRelPath.isNotEmpty())
            currentIndex_ = findIndexByRelativePathLocked (prevRelPath);
        else
            currentIndex_ = presets_.empty() ? -1 : 0;
    }

    void scanDirectoryRecursiveLocked (const juce::File& dir, FolderNode& node, int depth)
    {
        if (depth > 8)
            return;

        // 1. Scan subdirectories first (sorted naturally)
        auto childDirs = dir.findChildFiles (juce::File::findDirectories, false);
        std::sort (childDirs.begin(), childDirs.end(),
                   [] (const juce::File& a, const juce::File& b)
                   {
                       return a.getFileName().compareNatural (b.getFileName()) < 0;
                   });

        for (const auto& subDir : childDirs)
        {
            if (subDir.isSymbolicLink() || subDir.getFileName().startsWithChar ('.'))
                continue;

            FolderNode subNode;
            subNode.name = subDir.getFileName();
            scanDirectoryRecursiveLocked (subDir, subNode, depth + 1);

            if (! subNode.presetIndices.empty() || ! subNode.subFolders.empty())
                node.subFolders.push_back (std::move (subNode));
        }

        // 2. Scan XML preset files in this directory (sorted naturally)
        auto childFiles = dir.findChildFiles (juce::File::findFiles, false, "*.xml");
        std::sort (childFiles.begin(), childFiles.end(),
                   [] (const juce::File& a, const juce::File& b)
                   {
                       return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
                   });

        for (const auto& f : childFiles)
        {
            if (! isValidPresetXmlFile (f))
                continue;

            const int idx = static_cast<int> (presets_.size());
            PresetEntry entry;
            entry.file = f;
            entry.name = f.getFileNameWithoutExtension();
            entry.relativePath = makeRelativePath (f);
            presets_.push_back (std::move (entry));
            node.presetIndices.push_back (idx);
        }
    }

    void populateMenuRecursive (juce::PopupMenu& menu, const FolderNode& node, int presetIdBase) const
    {
        for (const auto& sub : node.subFolders)
        {
            juce::PopupMenu subMenu;
            populateMenuRecursive (subMenu, sub, presetIdBase);
            menu.addSubMenu (sub.name, subMenu);
        }

        if (! node.subFolders.empty() && ! node.presetIndices.empty())
            menu.addSeparator();

        for (int idx : node.presetIndices)
        {
            const bool isCurrent = (idx == currentIndex_);
            menu.addItem (presetIdBase + idx,
                          presets_[static_cast<size_t> (idx)].name,
                          true,
                          isCurrent);
        }
    }

    int findIndexByRelativePathLocked (const juce::String& relPath) const
    {
        for (size_t i = 0; i < presets_.size(); ++i)
        {
            if (presets_[i].relativePath.equalsIgnoreCase (relPath))
                return static_cast<int> (i);
        }
        return -1;
    }

    int findIndexByFileLocked (const juce::File& file) const
    {
        for (size_t i = 0; i < presets_.size(); ++i)
        {
            if (presets_[i].file == file)
                return static_cast<int> (i);
        }
        return -1;
    }

    mutable std::mutex mutex_;
    std::vector<PresetEntry> presets_;
    FolderNode rootNode_;
    int currentIndex_ = -1;
    juce::String currentRelativePath_;
};

} // namespace roomhhn16
