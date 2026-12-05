#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>

class HostAudioEngine : public juce::AudioIODeviceCallback,
                        public juce::MidiInputCallback
{
public:
    HostAudioEngine();
    ~HostAudioEngine() override;

    void setPluginInstance(std::unique_ptr<juce::AudioPluginInstance> newPlugin);
    juce::AudioPluginInstance* getPluginInstance() const noexcept { return activePlugin.get(); }
    void releasePluginInstance();

    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }

    void setTestToneEnabled(bool enabled) noexcept { testToneEnabled.store(enabled); }
    bool isTestToneEnabled() const noexcept { return testToneEnabled.load(); }

    void setMasterGain(float gainLinear) noexcept { masterGain.store(gainLinear); }
    float getMasterGain() const noexcept { return masterGain.load(); }

    float getOutputLevelLeft() const noexcept { return outputLevelL.load(); }
    float getOutputLevelRight() const noexcept { return outputLevelR.load(); }

    void enableAllMidiInputs();

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // MidiInputCallback
    void handleIncomingMidiMessage(juce::MidiInput* source,
                                   const juce::MidiMessage& message) override;

private:
    juce::AudioDeviceManager deviceManager;
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector midiCollector;

    juce::CriticalSection pluginLock;
    std::unique_ptr<juce::AudioPluginInstance> activePlugin;
    juce::AudioBuffer<float> processingBuffer;

    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;

    std::atomic<bool> testToneEnabled { false };
    std::atomic<float> masterGain { 0.85f };
    std::atomic<float> outputLevelL { 0.0f };
    std::atomic<float> outputLevelR { 0.0f };

    double testPhase1 = 0.0;
    double testPhase2 = 0.0;
    double testPhase3 = 0.0;
    double testEnvPhase = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HostAudioEngine)
};
