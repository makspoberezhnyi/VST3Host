#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <functional>

class PluginScanner : private juce::Thread,
                      private juce::AsyncUpdater
{
public:
    PluginScanner();
    ~PluginScanner() override;

    juce::AudioPluginFormatManager& getFormatManager() noexcept { return formatManager; }
    juce::KnownPluginList& getKnownPluginList() noexcept { return knownPluginList; }

    void startDefaultScan();
    void stopScan();
    bool isScanning() const noexcept { return isThreadRunning(); }

    /** Scans a specific .vst3 or .component file/bundle synchronously and returns matching descriptions. */
    juce::OwnedArray<juce::PluginDescription> scanSinglePluginFile(const juce::File& fileOrBundle);

    void savePluginList();
    void loadPluginList();

    std::function<void(float progress, juce::String currentPlugin)> onScanProgress;
    std::function<void()> onScanFinished;

private:
    void run() override;
    void handleAsyncUpdate() override;

    juce::File getAppDataDir() const;
    juce::File getPluginListFile() const;
    juce::File getDeadMansPedalFile() const;

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPluginList;

    juce::CriticalSection progressLock;
    float currentProgress = 0.0f;
    juce::String currentScannedName;
    bool scanJustFinished = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginScanner)
};
