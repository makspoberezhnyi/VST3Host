#include "HostAudioEngine.h"

HostAudioEngine::HostAudioEngine()
{
    deviceManager.initialiseWithDefaultDevices(2, 2);
    deviceManager.addAudioCallback(this);
    enableAllMidiInputs();
}

HostAudioEngine::~HostAudioEngine()
{
    deviceManager.removeAudioCallback(this);
    auto midiInputs = juce::MidiInput::getAvailableDevices();
    for (const auto& input : midiInputs)
        deviceManager.removeMidiInputDeviceCallback(input.identifier, this);

    releasePluginInstance();
}

void HostAudioEngine::enableAllMidiInputs()
{
    auto midiInputs = juce::MidiInput::getAvailableDevices();
    for (const auto& input : midiInputs)
    {
        if (!deviceManager.isMidiInputDeviceEnabled(input.identifier))
            deviceManager.setMidiInputDeviceEnabled(input.identifier, true);

        deviceManager.addMidiInputDeviceCallback(input.identifier, this);
    }
}

void HostAudioEngine::setPluginInstance(std::unique_ptr<juce::AudioPluginInstance> newPlugin)
{
    if (newPlugin != nullptr)
    {
        newPlugin->enableAllBuses();
        newPlugin->setPlayConfigDetails(
            juce::jmax(2, newPlugin->getTotalNumInputChannels()),
            juce::jmax(2, newPlugin->getTotalNumOutputChannels()),
            currentSampleRate,
            currentBlockSize);
        newPlugin->prepareToPlay(currentSampleRate, currentBlockSize);
    }

    std::unique_ptr<juce::AudioPluginInstance> oldPlugin;
    {
        const juce::ScopedLock sl(pluginLock);
        oldPlugin = std::move(activePlugin);
        activePlugin = std::move(newPlugin);

        const int maxCh = activePlugin != nullptr
            ? juce::jmax(2, activePlugin->getTotalNumInputChannels(), activePlugin->getTotalNumOutputChannels())
            : 2;
        processingBuffer.setSize(maxCh, juce::jmax(512, currentBlockSize));
    }

    if (oldPlugin != nullptr)
        oldPlugin->releaseResources();
}

void HostAudioEngine::releasePluginInstance()
{
    setPluginInstance(nullptr);
}

void HostAudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    currentSampleRate = device->getCurrentSampleRate() > 0 ? device->getCurrentSampleRate() : 44100.0;
    currentBlockSize = device->getCurrentBufferSizeSamples() > 0 ? device->getCurrentBufferSizeSamples() : 512;

    midiCollector.reset(currentSampleRate);

    const juce::ScopedLock sl(pluginLock);
    int maxCh = 2;
    if (activePlugin != nullptr)
    {
        maxCh = juce::jmax(2, activePlugin->getTotalNumInputChannels(), activePlugin->getTotalNumOutputChannels());
        activePlugin->prepareToPlay(currentSampleRate, currentBlockSize);
    }
    processingBuffer.setSize(maxCh, currentBlockSize);
}

void HostAudioEngine::audioDeviceStopped()
{
    const juce::ScopedLock sl(pluginLock);
    if (activePlugin != nullptr)
        activePlugin->releaseResources();

    outputLevelL.store(0.0f);
    outputLevelR.store(0.0f);
}

void HostAudioEngine::handleIncomingMidiMessage(juce::MidiInput* /*source*/,
                                                const juce::MidiMessage& message)
{
    midiCollector.addMessageToQueue(message);
    keyboardState.processNextMidiEvent(message);
}

void HostAudioEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                       int numInputChannels,
                                                       float* const* outputChannelData,
                                                       int numOutputChannels,
                                                       int numSamples,
                                                       const juce::AudioIODeviceCallbackContext& /*context*/)
{
    // Clear outputs first
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);

    juce::MidiBuffer midiBuffer;
    midiCollector.removeNextBlockOfMessages(midiBuffer, numSamples);
    keyboardState.processNextMidiBuffer(midiBuffer, 0, numSamples, true);

    const juce::ScopedTryLock tl(pluginLock);
    if (!tl.isLocked())
        return;

    const int requiredChannels = activePlugin != nullptr
        ? juce::jmax(2, activePlugin->getTotalNumInputChannels(), activePlugin->getTotalNumOutputChannels())
        : 2;

    if (processingBuffer.getNumChannels() < requiredChannels || processingBuffer.getNumSamples() < numSamples)
        processingBuffer.setSize(requiredChannels, numSamples, false, false, true);

    processingBuffer.clear();

    // Copy hardware audio input if present
    const int inChToCopy = juce::jmin(numInputChannels, requiredChannels);
    for (int ch = 0; ch < inChToCopy; ++ch)
        if (inputChannelData[ch] != nullptr)
            processingBuffer.copyFrom(ch, 0, inputChannelData[ch], numSamples);

    // Optional built-in test signal (pulsing warm chord loop for testing Effect plugins)
    if (testToneEnabled.load())
    {
        const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        const double inc1 = 220.0 / sr;       // A3
        const double inc2 = 277.1826 / sr;    // C#4
        const double inc3 = 329.6276 / sr;    // E4
        const double envInc = 1.25 / sr;      // 1.25 Hz rhythmic pluck envelope

        auto* left = processingBuffer.getWritePointer(0);
        auto* right = processingBuffer.getNumChannels() > 1 ? processingBuffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            double env = std::pow(1.0 - testEnvPhase, 3.0);
            double s1 = (testPhase1 * 2.0 - 1.0) * 0.35;
            double s2 = std::sin(testPhase2 * juce::MathConstants<double>::twoPi) * 0.35;
            double s3 = (testPhase3 < 0.5 ? 0.3 : -0.3);
            float sample = static_cast<float>((s1 + s2 + s3) * env * 0.25);

            left[i] += sample;
            if (right != nullptr)
                right[i] += sample;

            testPhase1 = std::fmod(testPhase1 + inc1, 1.0);
            testPhase2 = std::fmod(testPhase2 + inc2, 1.0);
            testPhase3 = std::fmod(testPhase3 + inc3, 1.0);
            testEnvPhase = std::fmod(testEnvPhase + envInc, 1.0);
        }
    }

    if (activePlugin != nullptr && !activePlugin->isSuspended())
    {
        juce::AudioBuffer<float> proxyBuffer(
            processingBuffer.getArrayOfWritePointers(),
            requiredChannels,
            numSamples);
        activePlugin->processBlock(proxyBuffer, midiBuffer);
    }

    const float gain = masterGain.load();
    const int outChToCopy = juce::jmin(numOutputChannels, processingBuffer.getNumChannels());
    for (int ch = 0; ch < outChToCopy; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
        {
            juce::FloatVectorOperations::copyWithMultiply(
                outputChannelData[ch],
                processingBuffer.getReadPointer(ch),
                gain,
                numSamples);
        }
    }

    float rmsL = numOutputChannels > 0 && outputChannelData[0] != nullptr
        ? processingBuffer.getRMSLevel(0, 0, numSamples) * gain
        : 0.0f;
    float rmsR = numOutputChannels > 1 && outputChannelData[1] != nullptr
        ? processingBuffer.getRMSLevel(1, 0, numSamples) * gain
        : rmsL;

    outputLevelL.store(juce::jmin(1.0f, rmsL * 1.8f));
    outputLevelR.store(juce::jmin(1.0f, rmsR * 1.8f));
}
