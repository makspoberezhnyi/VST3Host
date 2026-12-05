#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "HostAudioEngine.h"
#include "PluginScanner.h"
#include "PresetFileWriter.h"
#include "MacVisionOCR.h"
#include "PluginWindowOverlay.h"
#include "TagManager.h"

class PluginEditorWindow : public juce::DocumentWindow
{
public:
    PluginEditorWindow(const juce::String& name,
                       std::unique_ptr<juce::AudioProcessorEditor> editorComp,
                       std::function<void()> onWindowClosed);
    ~PluginEditorWindow() override;

    void closeButtonPressed() override;
    juce::AudioProcessorEditor* getEditor() const noexcept { return editor; }

private:
    juce::AudioProcessorEditor* editor = nullptr;
    std::function<void()> onClosedCallback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditorWindow)
};

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void timerCallback() override;

    // Plugin loading & management
    void rebuildFilteredPluginList();
    void loadPluginFromDescription(const juce::PluginDescription& desc);
    void promptToLoadPluginBundle();
    void openOrFocusPluginEditor();
    void closePluginEditor();
    void showAudioMidiSettings();

    // Exposed plugin presets
    void refreshExposedPresetsList();
    void rebuildFilteredExposedPresets();
    void selectExposedPresetAtRow(int row);
    void saveAllExposedPresetsInstantly();

    // Preset name reading & OCR
    enum class NameSourceMode
    {
        AutoApiThenOCR = 1,
        VisionOCROnly  = 2,
        PluginAPIOnly  = 3
    };

    juce::String detectCurrentPresetName(bool forceOCR = false);
    void startInteractiveOCRSelection();
    void startInteractiveTagOCRSelection();
    void startInteractiveClickPointSelection();
    void testNextPresetClick();

    // Instrument & Library OCR Tags
    void showTagManagerDialog();
    void refreshTagComboBox();
    juce::String getActiveInstrumentTag() const;
    void updateDisplayedOutputFolder();

    // Saving & loading presets
    void saveCurrentPresetToDisk(const juce::String& customName = {});
    void promptToLoadSavedPresetFile();
    void promptForOutputFolder();
    void revealOutputFolderInFinder();
    juce::File getEffectiveOutputFolder() const;
    void appendLogMessage(const juce::String& message);

    // Automated UI Stepper / Batch Ripper
    void toggleBatchStepper();
    void stopBatchStepper(const juce::String& reason);
    void performBatchStepperTick();

    // Core subsystems
    PluginScanner pluginScanner;
    HostAudioEngine audioEngine;
    PluginWindowOverlay windowOverlay;
    TagManager tagManager;
    std::unique_ptr<PluginEditorWindow> pluginEditorWindow;

    // Top bar controls
    juce::TextButton scanPluginsBtn { "Scan VST3 / AU" };
    juce::TextButton loadBundleBtn { "Open .vst3 / .component..." };
    juce::TextButton showEditorBtn { "Show Plugin GUI" };
    juce::TextButton loadPresetBtn { "Load .vstpreset / .aupreset..." };
    juce::ToggleButton testToneToggle { "Effect Test Audio" };
    juce::TextButton audioSettingsBtn { "Audio / MIDI Settings" };
    juce::Label statusBannerLabel;

    // Left panel: Plugin Browser
    juce::TextEditor pluginSearchBox;
    juce::ComboBox formatFilterCombo;
    juce::Array<juce::PluginDescription> filteredPlugins;
    juce::ListBox pluginListBox;
    juce::TextButton loadSelectedPluginBtn { "Load Selected Plugin" };

    // Center panel: Exposed Plugin Presets
    juce::Label exposedPresetsTitleLabel;
    juce::TextEditor presetSearchBox;
    juce::Array<ExposedPresetInfo> allExposedPresets;
    juce::Array<ExposedPresetInfo> filteredExposedPresets;
    juce::ListBox exposedPresetListBox;
    juce::TextButton saveSelectedExposedBtn { "Save Selected" };
    juce::TextButton saveAllExposedBtn { "Save All Exposed Presets Instantly" };

    // Right panel: Preset Name Reader, OCR, Auto-Save & UI Stepper
    juce::Label outputDirLabel;
    juce::TextButton browseOutputDirBtn { "Choose Folder..." };
    juce::TextButton revealOutputDirBtn { "Open in Finder" };
    juce::File baseOutputDirectory;

    // Instrument & Library Tags
    juce::TextEditor tagEditor;
    juce::ComboBox tagComboBox;
    juce::TextButton manageTagsBtn { "OCR Tags..." };
    juce::TextButton selectTagOCRRegionBtn { "Tag OCR Region" };
    juce::Label tagCoordsLabel;
    juce::Rectangle<int> tagOCRRegionInEditor;
    juce::ToggleButton saveToTagFolderToggle { "Organize into Tag / Library subfolders" };
    juce::ToggleButton autoMatchTagToggle { "Auto-detect tag from OCR text" };
    juce::Component::SafePointer<juce::DialogWindow> activeTagDialogWindow;
    bool isTagManuallySpecified = false;

    juce::ComboBox nameSourceCombo;
    juce::TextEditor presetNameEditor;
    juce::Label detectedSourceBadge;
    juce::TextButton refreshNameBtn { "Read Name" };
    juce::TextButton savePresetNowBtn { "Save Preset (.vstpreset / .aupreset)" };
    juce::ToggleButton overwriteExistingToggle { "Overwrite duplicate filenames" };
    juce::ToggleButton autoSaveOnChangeToggle { "Auto-Save on Preset Change" };

    // OCR Box controls
    juce::TextButton selectOCRRegionBtn { "Select OCR Region on Plugin GUI" };
    juce::TextButton testOCRBtn { "Run OCR Now" };
    juce::Label ocrCoordsLabel;
    juce::Rectangle<int> ocrRegionInEditor;
    juce::Image lastOCRPreviewImage;

    // UI Stepper / Auto-Ripper controls
    juce::TextButton pickNextBtnPointBtn { "Pick 'Next Preset' Button" };
    juce::TextButton testNextClickBtn { "Test Click" };
    juce::Label clickCoordsLabel;
    juce::Point<int> nextPresetClickPoint;
    juce::Slider stepperCountSlider;
    juce::Slider stepperDelayMsSlider;
    juce::TextButton startStopRipperBtn { "Start UI Auto-Ripper" };

    // Activity Log
    juce::TextEditor activityLog;

    // Bottom MIDI Keyboard
    juce::MidiKeyboardComponent midiKeyboard;

    // Auto-save & stepper state tracking
    uint64_t lastObservedStateHash = 0;
    uint64_t lastSavedStateHash = 0;
    juce::String lastSavedPresetName;
    int stableTicksSinceStateChange = 0;
    int timerTickCounter = 0;

    bool batchStepperRunning = false;
    int batchStepperRemaining = 0;
    int batchStepperSavedCount = 0;
    int batchStepperDuplicateStreak = 0;
    double lastBatchStepTimeMs = 0.0;
    bool batchStepWaitingForSettle = false;

    // Internal list models
    struct SimpleListModel : public juce::ListBoxModel
    {
        std::function<int()> getNumRowsFn;
        std::function<void(juce::Graphics&, int, int, int, bool)> paintRowFn;
        std::function<void(int)> onRowClickedFn;
        std::function<void(int)> onRowDoubleClickedFn;

        int getNumRows() override { return getNumRowsFn ? getNumRowsFn() : 0; }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (paintRowFn)
                paintRowFn(g, row, w, h, selected);
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override
        {
            if (onRowClickedFn)
                onRowClickedFn(row);
        }
        void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
        {
            if (onRowDoubleClickedFn)
                onRowDoubleClickedFn(row);
        }
    };

    SimpleListModel pluginListModel;
    SimpleListModel exposedPresetListModel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
