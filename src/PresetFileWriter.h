#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

struct ExposedPresetInfo
{
    int index = 0;
    juce::String name;
    bool isAUFactoryPreset = false;
    int auPresetNumber = 0;
};

struct PresetSaveResult
{
    bool success = false;
    juce::File savedFile;
    juce::String errorMessage;
};

class PresetFileWriter
{
public:
    enum class Format
    {
        VSTPreset,  // .vstpreset
        AUPreset,   // .aupreset
        Unknown
    };

    static Format getPluginNativeFormat(juce::AudioPluginInstance& plugin);
    static juce::String getFormatExtension(Format format);
    static juce::String getFormatDisplayName(Format format);

    /** Attempts to read the current preset/program name from the plugin via VST3 / AU APIs. */
    static juce::String readPresetNameFromPluginAPI(juce::AudioPluginInstance& plugin);

    /** Enumerates all presets/programs exposed by the plugin via JUCE or AU FactoryPresets. */
    static juce::Array<ExposedPresetInfo> getExposedPresets(juce::AudioPluginInstance& plugin);

    /** Selects an exposed preset by its ExposedPresetInfo descriptor. */
    static bool selectExposedPreset(juce::AudioPluginInstance& plugin, const ExposedPresetInfo& preset);

    /** Saves the current plugin state as a native .vstpreset or .aupreset file. */
    static PresetSaveResult savePreset(juce::AudioPluginInstance& plugin,
                                       const juce::File& targetDirectory,
                                       const juce::String& presetName,
                                       bool overwriteExisting = true);

    /** Loads a .vstpreset or .aupreset file into the currently active plugin. */
    static juce::Result loadPresetFile(juce::AudioPluginInstance& plugin,
                                       const juce::File& presetFile);

    /** Computes a 64-bit hash of the plugin's current state for change detection. */
    static uint64_t computeStateHash(juce::AudioPluginInstance& plugin);

    /** Sanitizes a preset name into a safe filename (without extension). */
    static juce::String sanitizePresetFilename(const juce::String& rawName);
};
