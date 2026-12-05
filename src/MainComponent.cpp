#include "MainComponent.h"

//==============================================================================
PluginEditorWindow::PluginEditorWindow(const juce::String& name,
                                       std::unique_ptr<juce::AudioProcessorEditor> editorComp,
                                       std::function<void()> onWindowClosed)
    : juce::DocumentWindow(name,
                           juce::Colour(0xff141820),
                           juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
      editor(editorComp.get()),
      onClosedCallback(std::move(onWindowClosed))
{
    setUsingNativeTitleBar(true);
    if (editor != nullptr)
    {
        setResizable(editor->isResizable(), false);
        setContentOwned(editorComp.release(), true);
    }
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
    toFront(true);
}

PluginEditorWindow::~PluginEditorWindow()
{
    clearContentComponent();
}

void PluginEditorWindow::closeButtonPressed()
{
    if (onClosedCallback)
        onClosedCallback();
}

//==============================================================================
MainComponent::MainComponent()
    : midiKeyboard(audioEngine.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setWantsKeyboardFocus(true);

    baseOutputDirectory = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                              .getChildFile("PluginPresets");
    if (!baseOutputDirectory.exists())
        baseOutputDirectory.createDirectory();

    // Configure Top Toolbar
    auto stylePrimaryBtn = [](juce::TextButton& b, juce::Colour bg) {
        b.setColour(juce::TextButton::buttonColourId, bg);
        b.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    };

    stylePrimaryBtn(scanPluginsBtn, juce::Colour(0xff2563eb));
    stylePrimaryBtn(loadBundleBtn, juce::Colour(0xff334155));
    stylePrimaryBtn(showEditorBtn, juce::Colour(0xff0d9488));
    stylePrimaryBtn(loadPresetBtn, juce::Colour(0xff475569));
    stylePrimaryBtn(audioSettingsBtn, juce::Colour(0xff334155));

    addAndMakeVisible(scanPluginsBtn);
    addAndMakeVisible(loadBundleBtn);
    addAndMakeVisible(showEditorBtn);
    addAndMakeVisible(loadPresetBtn);
    addAndMakeVisible(testToneToggle);
    addAndMakeVisible(audioSettingsBtn);
    addAndMakeVisible(statusBannerLabel);

    statusBannerLabel.setText("Ready. Scan or load a VST3 / AU plugin to begin.", juce::dontSendNotification);
    statusBannerLabel.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    statusBannerLabel.setFont(juce::FontOptions(13.0f));

    scanPluginsBtn.onClick = [this] {
        if (pluginScanner.isScanning())
        {
            pluginScanner.stopScan();
            scanPluginsBtn.setButtonText("Scan VST3 / AU");
            statusBannerLabel.setText("Plugin scan stopped.", juce::dontSendNotification);
        }
        else
        {
            scanPluginsBtn.setButtonText("Stop Scan");
            statusBannerLabel.setText("Scanning standard VST3 & AudioUnit folders...", juce::dontSendNotification);
            pluginScanner.startDefaultScan();
        }
    };

    pluginScanner.onScanProgress = [this](float prog, juce::String currentName) {
        statusBannerLabel.setText("[" + juce::String(juce::roundToInt(prog * 100.0f)) + "%] " + currentName,
                                  juce::dontSendNotification);
        rebuildFilteredPluginList();
    };

    pluginScanner.onScanFinished = [this] {
        scanPluginsBtn.setButtonText("Scan VST3 / AU");
        rebuildFilteredPluginList();
        statusBannerLabel.setText("Scan complete. Found "
                                      + juce::String(pluginScanner.getKnownPluginList().getNumTypes())
                                      + " plugins.",
                                  juce::dontSendNotification);
    };

    loadBundleBtn.onClick = [this] { promptToLoadPluginBundle(); };
    showEditorBtn.onClick = [this] { openOrFocusPluginEditor(); };
    loadPresetBtn.onClick = [this] { promptToLoadSavedPresetFile(); };
    testToneToggle.onClick = [this] { audioEngine.setTestToneEnabled(testToneToggle.getToggleState()); };
    audioSettingsBtn.onClick = [this] { showAudioMidiSettings(); };

    // Left Panel: Plugin Browser
    pluginSearchBox.setTextToShowWhenEmpty("Search plugins by name or vendor...", juce::Colour(0xff64748b));
    pluginSearchBox.onTextChange = [this] { rebuildFilteredPluginList(); };
    addAndMakeVisible(pluginSearchBox);

    formatFilterCombo.addItem("All Formats (VST3 + AU)", 1);
    formatFilterCombo.addItem("VST3 Only (.vstpreset)", 2);
    formatFilterCombo.addItem("AudioUnit Only (.aupreset)", 3);
    formatFilterCombo.addItem("Instruments Only", 4);
    formatFilterCombo.addItem("Effects Only", 5);
    formatFilterCombo.setSelectedId(1, juce::dontSendNotification);
    formatFilterCombo.onChange = [this] { rebuildFilteredPluginList(); };
    addAndMakeVisible(formatFilterCombo);

    pluginListModel.getNumRowsFn = [this] { return filteredPlugins.size(); };
    pluginListModel.paintRowFn = [this](juce::Graphics& g, int row, int w, int h, bool selected) {
        if (!juce::isPositiveAndBelow(row, filteredPlugins.size()))
            return;
        const auto& desc = filteredPlugins.getReference(row);

        if (selected)
            g.fillAll(juce::Colour(0xff1e3a8a));
        else if (row % 2 == 1)
            g.fillAll(juce::Colour(0xff131924));

        // Format badge
        const bool isVST3 = desc.pluginFormatName.containsIgnoreCase("VST3");
        juce::Rectangle<int> badgeRect(8, (h - 18) / 2, 44, 18);
        g.setColour(isVST3 ? juce::Colour(0xff0284c7) : juce::Colour(0xff7c3aed));
        g.fillRoundedRectangle(badgeRect.toFloat(), 4.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(isVST3 ? "VST3" : "AU", badgeRect, juce::Justification::centred, false);

        // Plugin Name & Manufacturer
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        g.drawText(desc.name, 60, 3, w - 68, h / 2, juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff94a3b8));
        g.setFont(juce::FontOptions(11.5f));
        juce::String sub = desc.manufacturerName + "  •  " + (desc.isInstrument ? "Instrument" : "Effect");
        g.drawText(sub, 60, h / 2, w - 68, h / 2 - 2, juce::Justification::centredLeft, true);
    };
    pluginListModel.onRowDoubleClickedFn = [this](int row) {
        if (juce::isPositiveAndBelow(row, filteredPlugins.size()))
            loadPluginFromDescription(filteredPlugins.getReference(row));
    };

    pluginListBox.setModel(&pluginListModel);
    pluginListBox.setRowHeight(40);
    pluginListBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff0f141d));
    addAndMakeVisible(pluginListBox);

    stylePrimaryBtn(loadSelectedPluginBtn, juce::Colour(0xff1d4ed8));
    loadSelectedPluginBtn.onClick = [this] {
        int row = pluginListBox.getSelectedRow();
        if (juce::isPositiveAndBelow(row, filteredPlugins.size()))
            loadPluginFromDescription(filteredPlugins.getReference(row));
    };
    addAndMakeVisible(loadSelectedPluginBtn);

    // Center Panel: Exposed Plugin Presets
    exposedPresetsTitleLabel.setText("Plugin Exposed Presets (0)", juce::dontSendNotification);
    exposedPresetsTitleLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    exposedPresetsTitleLabel.setColour(juce::Label::textColourId, juce::Colour(0xffe2e8f0));
    addAndMakeVisible(exposedPresetsTitleLabel);

    presetSearchBox.setTextToShowWhenEmpty("Filter exposed presets...", juce::Colour(0xff64748b));
    presetSearchBox.onTextChange = [this] { rebuildFilteredExposedPresets(); };
    addAndMakeVisible(presetSearchBox);

    exposedPresetListModel.getNumRowsFn = [this] { return filteredExposedPresets.size(); };
    exposedPresetListModel.paintRowFn = [this](juce::Graphics& g, int row, int w, int h, bool selected) {
        if (!juce::isPositiveAndBelow(row, filteredExposedPresets.size()))
            return;
        const auto& item = filteredExposedPresets.getReference(row);

        if (selected)
            g.fillAll(juce::Colour(0xff0f766e));
        else if (row % 2 == 1)
            g.fillAll(juce::Colour(0xff131924));

        g.setColour(juce::Colour(0xff64748b));
        g.setFont(juce::FontOptions(11.5f));
        g.drawText(juce::String(item.index + 1).paddedLeft('0', 3), 8, 0, 32, h, juce::Justification::centredLeft);

        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(13.0f));
        g.drawText(item.name, 44, 0, w - 50, h, juce::Justification::centredLeft, true);
    };
    exposedPresetListModel.onRowClickedFn = [this](int row) {
        selectExposedPresetAtRow(row);
    };
    exposedPresetListModel.onRowDoubleClickedFn = [this](int row) {
        selectExposedPresetAtRow(row);
        if (juce::isPositiveAndBelow(row, filteredExposedPresets.size()))
            saveCurrentPresetToDisk(filteredExposedPresets.getReference(row).name);
    };

    exposedPresetListBox.setModel(&exposedPresetListModel);
    exposedPresetListBox.setRowHeight(28);
    exposedPresetListBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff0f141d));
    addAndMakeVisible(exposedPresetListBox);

    stylePrimaryBtn(saveSelectedExposedBtn, juce::Colour(0xff0d9488));
    saveSelectedExposedBtn.onClick = [this] {
        int row = exposedPresetListBox.getSelectedRow();
        if (juce::isPositiveAndBelow(row, filteredExposedPresets.size()))
        {
            selectExposedPresetAtRow(row);
            saveCurrentPresetToDisk(filteredExposedPresets.getReference(row).name);
        }
        else
        {
            saveCurrentPresetToDisk();
        }
    };
    addAndMakeVisible(saveSelectedExposedBtn);

    stylePrimaryBtn(saveAllExposedBtn, juce::Colour(0xff059669));
    saveAllExposedBtn.onClick = [this] { saveAllExposedPresetsInstantly(); };
    addAndMakeVisible(saveAllExposedBtn);

    // Right Panel: Output Directory, Name Detection, OCR, Auto-Save, UI Stepper
    outputDirLabel.setText(baseOutputDirectory.getFullPathName(), juce::dontSendNotification);
    outputDirLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xff0f141d));
    outputDirLabel.setColour(juce::Label::textColourId, juce::Colour(0xffcbd5e1));
    outputDirLabel.setFont(juce::FontOptions(12.0f));
    addAndMakeVisible(outputDirLabel);

    stylePrimaryBtn(browseOutputDirBtn, juce::Colour(0xff334155));
    browseOutputDirBtn.onClick = [this] { promptForOutputFolder(); };
    addAndMakeVisible(browseOutputDirBtn);

    stylePrimaryBtn(revealOutputDirBtn, juce::Colour(0xff334155));
    revealOutputDirBtn.onClick = [this] { revealOutputFolderInFinder(); };
    addAndMakeVisible(revealOutputDirBtn);

    // Instrument & Library Tags
    tagEditor.setTextToShowWhenEmpty("Instrument / Library Tag (e.g. Bass, Piano)...", juce::Colour(0xff64748b));
    tagEditor.setFont(juce::FontOptions(13.5f));
    tagEditor.onTextChange = [this] {
        isTagManuallySpecified = tagEditor.getText().trim().isNotEmpty();
        updateDisplayedOutputFolder();
    };
    tagEditor.onReturnKey = [this] { updateDisplayedOutputFolder(); };
    addAndMakeVisible(tagEditor);

    tagComboBox.setTextWhenNothingSelected("Quick Tag Selector...");
    refreshTagComboBox();
    tagComboBox.onChange = [this] {
        if (tagComboBox.getSelectedId() == 1) // "<Clear / No Tag>"
        {
            tagEditor.setText("", juce::dontSendNotification);
            isTagManuallySpecified = false;
        }
        else if (tagComboBox.getSelectedId() > 1)
        {
            tagEditor.setText(tagComboBox.getText(), juce::dontSendNotification);
            isTagManuallySpecified = true;
        }
        updateDisplayedOutputFolder();
    };
    addAndMakeVisible(tagComboBox);

    stylePrimaryBtn(manageTagsBtn, juce::Colour(0xff0284c7));
    manageTagsBtn.onClick = [this] { showTagManagerDialog(); };
    addAndMakeVisible(manageTagsBtn);

    stylePrimaryBtn(selectTagOCRRegionBtn, juce::Colour(0xffd97706));
    selectTagOCRRegionBtn.onClick = [this] { startInteractiveTagOCRSelection(); };
    addAndMakeVisible(selectTagOCRRegionBtn);

    tagCoordsLabel.setText("Tag Box: Not set", juce::dontSendNotification);
    tagCoordsLabel.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    tagCoordsLabel.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(tagCoordsLabel);

    saveToTagFolderToggle.setToggleState(true, juce::dontSendNotification);
    saveToTagFolderToggle.onClick = [this] { updateDisplayedOutputFolder(); };
    addAndMakeVisible(saveToTagFolderToggle);

    autoMatchTagToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(autoMatchTagToggle);

    tagManager.onTagsChanged = [this] { refreshTagComboBox(); };

    nameSourceCombo.addItem("Auto (Plugin API -> Vision OCR fallback)", (int)NameSourceMode::AutoApiThenOCR);
    nameSourceCombo.addItem("Vision OCR Only (Read from Plugin GUI)", (int)NameSourceMode::VisionOCROnly);
    nameSourceCombo.addItem("Plugin API Only (Program / Factory Name)", (int)NameSourceMode::PluginAPIOnly);
    nameSourceCombo.setSelectedId((int)NameSourceMode::AutoApiThenOCR, juce::dontSendNotification);
    nameSourceCombo.onChange = [this] { detectCurrentPresetName(false); };
    addAndMakeVisible(nameSourceCombo);

    presetNameEditor.setTextToShowWhenEmpty("Detected or custom preset name...", juce::Colour(0xff64748b));
    presetNameEditor.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    addAndMakeVisible(presetNameEditor);

    detectedSourceBadge.setText("SOURCE: --", juce::dontSendNotification);
    detectedSourceBadge.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    detectedSourceBadge.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    addAndMakeVisible(detectedSourceBadge);

    stylePrimaryBtn(refreshNameBtn, juce::Colour(0xff334155));
    refreshNameBtn.onClick = [this] {
        auto name = detectCurrentPresetName(true);
        if (name.isNotEmpty())
            presetNameEditor.setText(name, juce::dontSendNotification);
    };
    addAndMakeVisible(refreshNameBtn);

    stylePrimaryBtn(savePresetNowBtn, juce::Colour(0xff16a34a));
    savePresetNowBtn.onClick = [this] { saveCurrentPresetToDisk(); };
    addAndMakeVisible(savePresetNowBtn);

    overwriteExistingToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(overwriteExistingToggle);

    autoSaveOnChangeToggle.setToggleState(false, juce::dontSendNotification);
    autoSaveOnChangeToggle.onClick = [this] {
        if (auto* p = audioEngine.getPluginInstance())
            lastSavedStateHash = PresetFileWriter::computeStateHash(*p);
        appendLogMessage(autoSaveOnChangeToggle.getToggleState()
                             ? "Auto-Save ON: Changing presets in the plugin will auto-export."
                             : "Auto-Save OFF.");
    };
    addAndMakeVisible(autoSaveOnChangeToggle);

    // OCR Region calibration controls
    stylePrimaryBtn(selectOCRRegionBtn, juce::Colour(0xff0284c7));
    selectOCRRegionBtn.onClick = [this] { startInteractiveOCRSelection(); };
    addAndMakeVisible(selectOCRRegionBtn);

    stylePrimaryBtn(testOCRBtn, juce::Colour(0xff334155));
    testOCRBtn.onClick = [this] {
        auto name = detectCurrentPresetName(true);
        if (name.isNotEmpty())
            presetNameEditor.setText(name, juce::dontSendNotification);
    };
    addAndMakeVisible(testOCRBtn);

    ocrCoordsLabel.setText("OCR Box: Not selected (click 'Select OCR Region')", juce::dontSendNotification);
    ocrCoordsLabel.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    ocrCoordsLabel.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(ocrCoordsLabel);

    // Automated UI Stepper controls
    stylePrimaryBtn(pickNextBtnPointBtn, juce::Colour(0xffd97706));
    pickNextBtnPointBtn.onClick = [this] { startInteractiveClickPointSelection(); };
    addAndMakeVisible(pickNextBtnPointBtn);

    stylePrimaryBtn(testNextClickBtn, juce::Colour(0xff334155));
    testNextClickBtn.onClick = [this] { testNextPresetClick(); };
    addAndMakeVisible(testNextClickBtn);

    clickCoordsLabel.setText("Next Button Point: Not set", juce::dontSendNotification);
    clickCoordsLabel.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    clickCoordsLabel.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(clickCoordsLabel);

    stepperCountSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    stepperCountSlider.setRange(1, 3000, 1);
    stepperCountSlider.setValue(32, juce::dontSendNotification);
    stepperCountSlider.setTextValueSuffix(" presets");
    stepperCountSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 22);
    addAndMakeVisible(stepperCountSlider);

    stepperDelayMsSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    stepperDelayMsSlider.setRange(150, 2500, 25);
    stepperDelayMsSlider.setValue(450, juce::dontSendNotification);
    stepperDelayMsSlider.setTextValueSuffix(" ms delay");
    stepperDelayMsSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 22);
    addAndMakeVisible(stepperDelayMsSlider);

    stylePrimaryBtn(startStopRipperBtn, juce::Colour(0xff7c3aed));
    startStopRipperBtn.onClick = [this] { toggleBatchStepper(); };
    addAndMakeVisible(startStopRipperBtn);

    // Activity Log
    activityLog.setMultiLine(true);
    activityLog.setReadOnly(true);
    activityLog.setScrollbarsShown(true);
    activityLog.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0b0f17));
    activityLog.setColour(juce::TextEditor::textColourId, juce::Colour(0xffa7f3d0));
    activityLog.setFont(juce::FontOptions(12.0f));
    addAndMakeVisible(activityLog);

    // Bottom MIDI Keyboard
    midiKeyboard.setAvailableRange(24, 96);
    midiKeyboard.setLowestVisibleKey(36);
    addAndMakeVisible(midiKeyboard);

    rebuildFilteredPluginList();
    appendLogMessage("Welcome! Output folder: " + getEffectiveOutputFolder().getFullPathName());

    if (pluginScanner.getKnownPluginList().getNumTypes() == 0)
    {
        appendLogMessage("Scanning installed VST3 and AudioUnit plugins in background...");
        scanPluginsBtn.setButtonText("Stop Scan");
        pluginScanner.startDefaultScan();
    }

    startTimer(60); // ~16 Hz UI & state monitor timer
    setSize(1320, 890);
}

MainComponent::~MainComponent()
{
    stopTimer();
    if (activeTagDialogWindow != nullptr)
        activeTagDialogWindow->exitModalState(0);
    windowOverlay.dismiss();
    closePluginEditor();
    audioEngine.releasePluginInstance();
}

//==============================================================================
void MainComponent::rebuildFilteredPluginList()
{
    filteredPlugins.clear();
    const auto query = pluginSearchBox.getText().trim().toLowerCase();
    const int filterId = formatFilterCombo.getSelectedId();

    for (const auto& desc : pluginScanner.getKnownPluginList().getTypes())
    {
        if (filterId == 2 && !desc.pluginFormatName.containsIgnoreCase("VST3"))
            continue;
        if (filterId == 3 && !desc.pluginFormatName.containsIgnoreCase("AudioUnit") && !desc.pluginFormatName.containsIgnoreCase("AU"))
            continue;
        if (filterId == 4 && !desc.isInstrument)
            continue;
        if (filterId == 5 && desc.isInstrument)
            continue;

        if (query.isNotEmpty())
        {
            const bool match = desc.name.toLowerCase().contains(query)
                            || desc.manufacturerName.toLowerCase().contains(query)
                            || desc.category.toLowerCase().contains(query);
            if (!match)
                continue;
        }

        filteredPlugins.add(desc);
    }

    std::sort(filteredPlugins.begin(), filteredPlugins.end(), [](const juce::PluginDescription& a, const juce::PluginDescription& b) {
        int cmp = a.name.compareNatural(b.name);
        if (cmp != 0)
            return cmp < 0;
        return a.pluginFormatName.compareNatural(b.pluginFormatName) < 0;
    });

    pluginListBox.updateContent();
    pluginListBox.repaint();
}

void MainComponent::loadPluginFromDescription(const juce::PluginDescription& initialDesc)
{
    stopBatchStepper("Loaded new plugin");
    windowOverlay.dismiss();
    closePluginEditor();

    juce::PluginDescription desc = initialDesc;
    if (desc.pluginFormatName.containsIgnoreCase("VST3") && desc.uniqueId == 0 && desc.deprecatedUid == 0)
    {
        auto scanned = pluginScanner.scanSinglePluginFile(juce::File(desc.fileOrIdentifier));
        if (!scanned.isEmpty())
        {
            desc = *scanned.getFirst();
            rebuildFilteredPluginList();
        }
    }

    statusBannerLabel.setText("Loading " + desc.name + " (" + desc.pluginFormatName + ")...", juce::dontSendNotification);
    appendLogMessage("Instantiating " + desc.name + " [" + desc.pluginFormatName + "]...");

    juce::String errorMessage;
    const double sr = audioEngine.getDeviceManager().getCurrentAudioDevice()
                    ? audioEngine.getDeviceManager().getCurrentAudioDevice()->getCurrentSampleRate()
                    : 44100.0;
    const int blockSize = audioEngine.getDeviceManager().getCurrentAudioDevice()
                        ? audioEngine.getDeviceManager().getCurrentAudioDevice()->getCurrentBufferSizeSamples()
                        : 512;

    auto instance = pluginScanner.getFormatManager().createPluginInstance(desc, sr, blockSize, errorMessage);
    if (instance == nullptr)
    {
        statusBannerLabel.setText("Failed to load " + desc.name + ": " + errorMessage, juce::dontSendNotification);
        appendLogMessage("ERROR loading plugin: " + errorMessage);
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Plugin Load Error",
                                               "Could not load " + desc.name + ":\n" + errorMessage);
        return;
    }

    audioEngine.setPluginInstance(std::move(instance));
    auto* active = audioEngine.getPluginInstance();

    const auto format = PresetFileWriter::getPluginNativeFormat(*active);
    const auto ext = PresetFileWriter::getFormatExtension(format);
    savePresetNowBtn.setButtonText("Save Preset (" + ext + ")");

    outputDirLabel.setText(getEffectiveOutputFolder().getFullPathName(), juce::dontSendNotification);

    refreshExposedPresetsList();
    openOrFocusPluginEditor();

    lastObservedStateHash = PresetFileWriter::computeStateHash(*active);
    lastSavedStateHash = lastObservedStateHash;

    auto initialName = detectCurrentPresetName(false);
    if (initialName.isNotEmpty())
        presetNameEditor.setText(initialName, juce::dontSendNotification);
    else
        presetNameEditor.setText("Init Preset", juce::dontSendNotification);

    statusBannerLabel.setText("Loaded " + desc.name + " (" + desc.pluginFormatName + ") — Saves as " + ext,
                              juce::dontSendNotification);
    appendLogMessage("Loaded " + desc.name + ". Target format: " + PresetFileWriter::getFormatDisplayName(format));
}

void MainComponent::promptToLoadPluginBundle()
{
    auto chooser = std::make_shared<juce::FileChooser>(
        "Select a VST3 (.vst3) or AudioUnit (.component) Bundle",
        juce::File("/Library/Audio/Plug-Ins"),
        "*.vst3;*.component");

    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::canSelectDirectories,
                         [this, chooser](const juce::FileChooser& fc) {
                             auto file = fc.getResult();
                             if (!file.exists())
                                 return;

                             auto found = pluginScanner.scanSinglePluginFile(file);
                             rebuildFilteredPluginList();

                             if (!found.isEmpty())
                             {
                                 loadPluginFromDescription(*found.getFirst());
                             }
                             else
                             {
                                 juce::AlertWindow::showMessageBoxAsync(
                                     juce::MessageBoxIconType::WarningIcon,
                                     "No Plugin Found",
                                     "Could not find a valid VST3 or AudioUnit plugin in:\n" + file.getFullPathName());
                             }
                         });
}

void MainComponent::openOrFocusPluginEditor()
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
    {
        appendLogMessage("No plugin is currently loaded.");
        return;
    }

    if (pluginEditorWindow != nullptr)
    {
        pluginEditorWindow->toFront(true);
        return;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
    if (editor == nullptr)
        editor = std::make_unique<juce::GenericAudioProcessorEditor>(*plugin);

    const auto title = plugin->getName() + " (" + plugin->getPluginDescription().pluginFormatName + ")";
    pluginEditorWindow = std::make_unique<PluginEditorWindow>(
        title,
        std::move(editor),
        [this] { closePluginEditor(); });
}

void MainComponent::closePluginEditor()
{
    windowOverlay.dismiss();
    pluginEditorWindow.reset();
}

void MainComponent::showAudioMidiSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent(
        audioEngine.getDeviceManager(),
        0, 2,
        2, 2,
        true, false,
        true, false);
    selector->setSize(520, 440);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(selector);
    opts.dialogTitle = "Audio & MIDI Device Settings";
    opts.dialogBackgroundColour = juce::Colour(0xff141820);
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();
}

//==============================================================================
void MainComponent::refreshExposedPresetsList()
{
    allExposedPresets.clear();
    if (auto* plugin = audioEngine.getPluginInstance())
        allExposedPresets = PresetFileWriter::getExposedPresets(*plugin);

    exposedPresetsTitleLabel.setText("Plugin Exposed Presets (" + juce::String(allExposedPresets.size()) + ")",
                                     juce::dontSendNotification);
    rebuildFilteredExposedPresets();
}

void MainComponent::rebuildFilteredExposedPresets()
{
    filteredExposedPresets.clear();
    const auto q = presetSearchBox.getText().trim().toLowerCase();

    for (const auto& p : allExposedPresets)
    {
        if (q.isEmpty() || p.name.toLowerCase().contains(q))
            filteredExposedPresets.add(p);
    }

    exposedPresetListBox.updateContent();
    exposedPresetListBox.repaint();
}

void MainComponent::selectExposedPresetAtRow(int row)
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr || !juce::isPositiveAndBelow(row, filteredExposedPresets.size()))
        return;

    const auto& preset = filteredExposedPresets.getReference(row);
    if (PresetFileWriter::selectExposedPreset(*plugin, preset))
    {
        presetNameEditor.setText(preset.name, juce::dontSendNotification);
        detectedSourceBadge.setText("SOURCE: PLUGIN LIST #" + juce::String(preset.index + 1), juce::dontSendNotification);
        lastObservedStateHash = PresetFileWriter::computeStateHash(*plugin);
        appendLogMessage("Selected preset [" + juce::String(preset.index + 1) + "]: " + preset.name);
    }
}

void MainComponent::saveAllExposedPresetsInstantly()
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
    {
        appendLogMessage("Load a plugin first before exporting presets.");
        return;
    }

    if (allExposedPresets.isEmpty())
    {
        appendLogMessage("This plugin does not expose a program/factory preset list via the SDK. "
                         "Use Vision OCR + UI Auto-Ripper on the right panel instead!");
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon,
            "No SDK Presets Exposed",
            "This plugin uses an internal custom browser and exposes 0 presets via the VST3/AU program list.\n\n"
            "You can use the 'Select OCR Region' and 'Pick Next Preset Button' tools on the right to automatically rip presets from its GUI!");
        return;
    }

    const bool overwrite = overwriteExistingToggle.getToggleState();
    int successCount = 0;

    appendLogMessage("Batch exporting all " + juce::String(allExposedPresets.size())
                     + " exposed presets...");

    for (const auto& preset : allExposedPresets)
    {
        PresetFileWriter::selectExposedPreset(*plugin, preset);

        if (autoMatchTagToggle.getToggleState() && !isTagManuallySpecified)
        {
            auto matched = tagManager.detectTagFromText(preset.name);
            tagEditor.setText(matched, juce::dontSendNotification);
        }

        const auto targetDir = getEffectiveOutputFolder();
        auto res = PresetFileWriter::savePreset(*plugin, targetDir, preset.name, overwrite);
        if (res.success)
            ++successCount;
    }

    appendLogMessage("Instant export complete! Saved " + juce::String(successCount) + " / "
                     + juce::String(allExposedPresets.size()) + " presets.");
    statusBannerLabel.setText("Exported " + juce::String(successCount) + " presets",
                              juce::dontSendNotification);
}

//==============================================================================
juce::String MainComponent::detectCurrentPresetName(bool forceOCR)
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
        return {};

    const auto mode = static_cast<NameSourceMode>(nameSourceCombo.getSelectedId());

    // Check Tag OCR region if one is calibrated
    if (pluginEditorWindow != nullptr && pluginEditorWindow->getEditor() != nullptr && !tagOCRRegionInEditor.isEmpty())
    {
        auto tagRes = MacVisionOCR::recognizeTextInComponent(*pluginEditorWindow->getEditor(), tagOCRRegionInEditor);
        if (tagRes.success && tagRes.recognizedText.isNotEmpty())
        {
            tagEditor.setText(tagRes.recognizedText, juce::dontSendNotification);
            updateDisplayedOutputFolder();
        }
    }

    // 1. Try Plugin API if allowed and not forcing OCR
    if (!forceOCR && (mode == NameSourceMode::AutoApiThenOCR || mode == NameSourceMode::PluginAPIOnly))
    {
        auto apiName = PresetFileWriter::readPresetNameFromPluginAPI(*plugin);
        if (apiName.isNotEmpty())
        {
            detectedSourceBadge.setText("SOURCE: PLUGIN API", juce::dontSendNotification);
            detectedSourceBadge.setColour(juce::Label::textColourId, juce::Colour(0xff34d399));

            if (autoMatchTagToggle.getToggleState() && tagOCRRegionInEditor.isEmpty())
            {
                auto matched = tagManager.detectTagFromText(apiName);
                if (matched.isNotEmpty())
                {
                    tagEditor.setText(matched, juce::dontSendNotification);
                    updateDisplayedOutputFolder();
                }
                else if (!isTagManuallySpecified)
                {
                    tagEditor.setText("", juce::dontSendNotification);
                    updateDisplayedOutputFolder();
                }
            }

            return apiName;
        }
    }

    // 2. Try Vision OCR if allowed or forced
    if (forceOCR || mode == NameSourceMode::AutoApiThenOCR || mode == NameSourceMode::VisionOCROnly)
    {
        if (pluginEditorWindow != nullptr && pluginEditorWindow->getEditor() != nullptr)
        {
            auto* ed = pluginEditorWindow->getEditor();
            auto region = ocrRegionInEditor.isEmpty() ? ed->getLocalBounds() : ocrRegionInEditor;
            auto ocrRes = MacVisionOCR::recognizeTextInComponent(*ed, region);

            if (ocrRes.capturedPreview.isValid())
            {
                lastOCRPreviewImage = ocrRes.capturedPreview;
                repaint();
            }

            if (ocrRes.success && ocrRes.recognizedText.isNotEmpty())
            {
                detectedSourceBadge.setText("SOURCE: VISION OCR", juce::dontSendNotification);
                detectedSourceBadge.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));

                if (autoMatchTagToggle.getToggleState() && tagOCRRegionInEditor.isEmpty())
                {
                    auto matched = tagManager.detectTagFromText(ocrRes.recognizedText);
                    if (matched.isNotEmpty())
                    {
                        tagEditor.setText(matched, juce::dontSendNotification);
                        updateDisplayedOutputFolder();
                    }
                    else if (!isTagManuallySpecified)
                    {
                        tagEditor.setText("", juce::dontSendNotification);
                        updateDisplayedOutputFolder();
                    }
                }

                return ocrRes.recognizedText;
            }
            else if (forceOCR)
            {
                appendLogMessage("OCR Notice: " + ocrRes.errorMessage);
            }
        }
        else if (forceOCR)
        {
            appendLogMessage("Open the plugin GUI window first to run Vision OCR.");
        }
    }

    return {};
}

void MainComponent::startInteractiveOCRSelection()
{
    openOrFocusPluginEditor();
    if (pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
        return;

    auto* ed = pluginEditorWindow->getEditor();
    statusBannerLabel.setText("Drag a box around the preset name on the plugin window...", juce::dontSendNotification);

    windowOverlay.beginSelectingOCRRegion(
        *ed,
        ocrRegionInEditor,
        tagOCRRegionInEditor,
        nextPresetClickPoint,
        [this](juce::Rectangle<int> pickedRect) {
            ocrRegionInEditor = pickedRect;
            ocrCoordsLabel.setText("OCR Box: (" + juce::String(pickedRect.getX()) + ", "
                                       + juce::String(pickedRect.getY()) + ") "
                                       + juce::String(pickedRect.getWidth()) + "x"
                                       + juce::String(pickedRect.getHeight()),
                                   juce::dontSendNotification);

            // Switch combo to Vision OCR Only or Auto and immediately run OCR
            if (nameSourceCombo.getSelectedId() == (int)NameSourceMode::PluginAPIOnly)
                nameSourceCombo.setSelectedId((int)NameSourceMode::VisionOCROnly, juce::dontSendNotification);

            auto recognized = detectCurrentPresetName(true);
            if (recognized.isNotEmpty())
            {
                presetNameEditor.setText(recognized, juce::dontSendNotification);
                appendLogMessage("Vision OCR recognized preset name: \"" + recognized + "\"");
                statusBannerLabel.setText("OCR recognized: " + recognized, juce::dontSendNotification);
            }
            else
            {
                appendLogMessage("OCR region set, but no text was recognized in that box.");
            }
            repaint();
        });
}

void MainComponent::startInteractiveTagOCRSelection()
{
    openOrFocusPluginEditor();
    if (pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
        return;

    auto* ed = pluginEditorWindow->getEditor();
    statusBannerLabel.setText("Drag a box around the Instrument/Library Tag on the plugin window...", juce::dontSendNotification);

    windowOverlay.beginSelectingTagOCRRegion(
        *ed,
        ocrRegionInEditor,
        tagOCRRegionInEditor,
        nextPresetClickPoint,
        [this](juce::Rectangle<int> pickedRect) {
            tagOCRRegionInEditor = pickedRect;
            tagCoordsLabel.setText("Tag Box: (" + juce::String(pickedRect.getX()) + ", "
                                       + juce::String(pickedRect.getY()) + ") "
                                       + juce::String(pickedRect.getWidth()) + "x"
                                       + juce::String(pickedRect.getHeight()),
                                   juce::dontSendNotification);

            if (pluginEditorWindow != nullptr && pluginEditorWindow->getEditor() != nullptr)
            {
                auto tagRes = MacVisionOCR::recognizeTextInComponent(*pluginEditorWindow->getEditor(), tagOCRRegionInEditor);
                if (tagRes.success && tagRes.recognizedText.isNotEmpty())
                {
                    tagEditor.setText(tagRes.recognizedText, juce::dontSendNotification);
                    updateDisplayedOutputFolder();
                    appendLogMessage("Vision OCR recognized tag: \"" + tagRes.recognizedText + "\"");
                    statusBannerLabel.setText("Tag recognized: " + tagRes.recognizedText, juce::dontSendNotification);
                }
                else
                {
                    appendLogMessage("Tag region set, but no text was recognized in that box.");
                }
            }
            repaint();
        });
}

void MainComponent::startInteractiveClickPointSelection()
{
    openOrFocusPluginEditor();
    if (pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
        return;

    auto* ed = pluginEditorWindow->getEditor();
    statusBannerLabel.setText("Click on the 'Next Preset' arrow/button inside the plugin window...",
                              juce::dontSendNotification);

    windowOverlay.beginSelectingClickPoint(
        *ed,
        ocrRegionInEditor,
        tagOCRRegionInEditor,
        nextPresetClickPoint,
        [this](juce::Point<int> pt) {
            nextPresetClickPoint = pt;
            clickCoordsLabel.setText("Next Button Point: (" + juce::String(pt.x) + ", " + juce::String(pt.y) + ")",
                                     juce::dontSendNotification);
            appendLogMessage("Set 'Next Preset' click point to (" + juce::String(pt.x) + ", " + juce::String(pt.y) + ").");
            statusBannerLabel.setText("Next Preset button recorded at (" + juce::String(pt.x) + ", " + juce::String(pt.y) + ").",
                                      juce::dontSendNotification);
        });
}

void MainComponent::showTagManagerDialog()
{
    if (activeTagDialogWindow != nullptr)
    {
        activeTagDialogWindow->toFront(true);
        return;
    }

    auto* dialog = new TagManagerComponent(tagManager);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(dialog);
    opts.dialogTitle = "Instrument & Library OCR Tags";
    opts.dialogBackgroundColour = juce::Colour(0xff141820);
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    activeTagDialogWindow = opts.launchAsync();
}

void MainComponent::refreshTagComboBox()
{
    tagComboBox.clear(juce::dontSendNotification);
    tagComboBox.addItem("<Clear / No Tag>", 1);

    int id = 2;
    for (const auto& tag : tagManager.getTags())
    {
        tagComboBox.addItem(tag, id++);
    }
}

juce::String MainComponent::getActiveInstrumentTag() const
{
    return tagEditor.getText().trim();
}

void MainComponent::updateDisplayedOutputFolder()
{
    outputDirLabel.setText(getEffectiveOutputFolder().getFullPathName(), juce::dontSendNotification);
}

void MainComponent::testNextPresetClick()
{
    if (pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
    {
        appendLogMessage("Open the plugin GUI window first.");
        return;
    }

    if (nextPresetClickPoint.x <= 0 && nextPresetClickPoint.y <= 0)
    {
        appendLogMessage("Pick the 'Next Preset' button point first.");
        return;
    }

    if (MacVisionOCR::simulateClickInComponent(*pluginEditorWindow->getEditor(), nextPresetClickPoint))
    {
        appendLogMessage("Simulated click at (" + juce::String(nextPresetClickPoint.x)
                         + ", " + juce::String(nextPresetClickPoint.y) + ").");

        juce::Timer::callAfterDelay(300, [this] {
            if (audioEngine.getPluginInstance() != nullptr)
            {
                auto name = detectCurrentPresetName(!ocrRegionInEditor.isEmpty());
                if (name.isNotEmpty())
                    presetNameEditor.setText(name, juce::dontSendNotification);
            }
        });
    }
}

//==============================================================================
juce::File MainComponent::getEffectiveOutputFolder() const
{
    juce::File folder = baseOutputDirectory;
    if (auto* plugin = audioEngine.getPluginInstance())
    {
        auto safePluginFolder = PresetFileWriter::sanitizePresetFilename(plugin->getName());
        folder = folder.getChildFile(safePluginFolder);
    }

    if (saveToTagFolderToggle.getToggleState())
    {
        auto tag = getActiveInstrumentTag();
        if (tag.isNotEmpty())
        {
            auto safeTag = PresetFileWriter::sanitizePresetFilename(tag);
            if (safeTag.isNotEmpty())
                folder = folder.getChildFile(safeTag);
        }
    }

    return folder;
}

void MainComponent::saveCurrentPresetToDisk(const juce::String& customName)
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
    {
        appendLogMessage("Cannot save: No plugin loaded.");
        return;
    }

    juce::String nameToUse = customName.trim();
    if (nameToUse.isEmpty())
    {
        // Refresh from OCR if in VisionOCROnly mode
        if (nameSourceCombo.getSelectedId() == (int)NameSourceMode::VisionOCROnly
            || presetNameEditor.getText().trim().isEmpty())
        {
            auto detected = detectCurrentPresetName(nameSourceCombo.getSelectedId() == (int)NameSourceMode::VisionOCROnly);
            if (detected.isNotEmpty())
                presetNameEditor.setText(detected, juce::dontSendNotification);
        }
        nameToUse = presetNameEditor.getText().trim();
    }

    if (nameToUse.isEmpty())
        nameToUse = "Preset_" + juce::Time::getCurrentTime().formatted("%H%M%S");

    const auto outDir = getEffectiveOutputFolder();
    const auto res = PresetFileWriter::savePreset(*plugin,
                                                  outDir,
                                                  nameToUse,
                                                  overwriteExistingToggle.getToggleState());
    if (res.success)
    {
        lastSavedStateHash = PresetFileWriter::computeStateHash(*plugin);
        lastSavedPresetName = nameToUse;
        appendLogMessage("Saved: " + res.savedFile.getFileName() + " -> " + outDir.getFullPathName());
        statusBannerLabel.setText("Saved " + res.savedFile.getFileName(), juce::dontSendNotification);
    }
    else
    {
        appendLogMessage("ERROR saving preset: " + res.errorMessage);
        statusBannerLabel.setText("Save failed: " + res.errorMessage, juce::dontSendNotification);
    }
}

void MainComponent::promptToLoadSavedPresetFile()
{
    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
    {
        appendLogMessage("Load a VST3 or AU plugin first before loading a preset file.");
        return;
    }

    auto chooser = std::make_shared<juce::FileChooser>(
        "Load .vstpreset or .aupreset File",
        getEffectiveOutputFolder(),
        "*.vstpreset;*.aupreset");

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this, chooser](const juce::FileChooser& fc) {
                             auto file = fc.getResult();
                             if (!file.existsAsFile())
                                 return;

                             if (auto* p = audioEngine.getPluginInstance())
                             {
                                 auto res = PresetFileWriter::loadPresetFile(*p, file);
                                 if (res.wasOk())
                                 {
                                     presetNameEditor.setText(file.getFileNameWithoutExtension(), juce::dontSendNotification);
                                     appendLogMessage("Loaded preset file: " + file.getFileName());
                                     statusBannerLabel.setText("Loaded " + file.getFileName(), juce::dontSendNotification);
                                 }
                                 else
                                 {
                                     appendLogMessage("ERROR loading preset: " + res.getErrorMessage());
                                 }
                             }
                         });
}

void MainComponent::promptForOutputFolder()
{
    auto chooser = std::make_shared<juce::FileChooser>(
        "Choose Base Folder for Saved Presets",
        baseOutputDirectory);

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                         [this, chooser](const juce::FileChooser& fc) {
                             auto dir = fc.getResult();
                             if (dir != juce::File())
                             {
                                 baseOutputDirectory = dir;
                                 outputDirLabel.setText(getEffectiveOutputFolder().getFullPathName(),
                                                        juce::dontSendNotification);
                                 appendLogMessage("Output folder set to: " + getEffectiveOutputFolder().getFullPathName());
                             }
                         });
}

void MainComponent::revealOutputFolderInFinder()
{
    auto dir = getEffectiveOutputFolder();
    if (!dir.exists())
        dir.createDirectory();
    dir.revealToUser();
}

void MainComponent::appendLogMessage(const juce::String& message)
{
    auto timestamp = juce::Time::getCurrentTime().formatted("[%H:%M:%S] ");
    activityLog.moveCaretToEnd();
    activityLog.insertTextAtCaret(timestamp + message + "\n");
    activityLog.moveCaretToEnd();
}

//==============================================================================
void MainComponent::toggleBatchStepper()
{
    if (batchStepperRunning)
    {
        stopBatchStepper("Stopped by user.");
        return;
    }

    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr)
    {
        appendLogMessage("Load a plugin first before starting the UI Auto-Ripper.");
        return;
    }

    openOrFocusPluginEditor();
    if (pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
    {
        appendLogMessage("Plugin editor window must be open for the UI Auto-Ripper.");
        return;
    }

    if (nextPresetClickPoint.x <= 0 && nextPresetClickPoint.y <= 0)
    {
        appendLogMessage("Please click 'Pick Next Preset Button' first so the ripper knows where to click.");
        return;
    }

    batchStepperRunning = true;
    batchStepperRemaining = (int)stepperCountSlider.getValue();
    batchStepperSavedCount = 0;
    batchStepperDuplicateStreak = 0;
    batchStepWaitingForSettle = false;
    lastBatchStepTimeMs = 0.0;

    startStopRipperBtn.setButtonText("Stop UI Auto-Ripper");
    startStopRipperBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffdc2626));
    appendLogMessage("Started UI Auto-Ripper for up to " + juce::String(batchStepperRemaining) + " presets...");
}

void MainComponent::stopBatchStepper(const juce::String& reason)
{
    if (!batchStepperRunning)
        return;

    batchStepperRunning = false;
    batchStepWaitingForSettle = false;
    startStopRipperBtn.setButtonText("Start UI Auto-Ripper");
    startStopRipperBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff7c3aed));
    appendLogMessage("UI Auto-Ripper finished (" + reason + "). Saved "
                     + juce::String(batchStepperSavedCount) + " presets.");
}

void MainComponent::performBatchStepperTick()
{
    if (!batchStepperRunning)
        return;

    auto* plugin = audioEngine.getPluginInstance();
    if (plugin == nullptr || pluginEditorWindow == nullptr || pluginEditorWindow->getEditor() == nullptr)
    {
        stopBatchStepper("Plugin window closed");
        return;
    }

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double delayMs = stepperDelayMsSlider.getValue();

    if (!batchStepWaitingForSettle)
    {
        // Step 1: Read current preset name & save
        const bool useOCR = !ocrRegionInEditor.isEmpty()
                         || nameSourceCombo.getSelectedId() == (int)NameSourceMode::VisionOCROnly;
        juce::String detectedName = detectCurrentPresetName(useOCR);
        if (detectedName.isEmpty())
            detectedName = "Preset_" + juce::String(batchStepperSavedCount + 1).paddedLeft('0', 3);

        presetNameEditor.setText(detectedName, juce::dontSendNotification);

        uint64_t currentHash = PresetFileWriter::computeStateHash(*plugin);
        if (batchStepperSavedCount > 0 && currentHash == lastSavedStateHash && detectedName == lastSavedPresetName)
        {
            ++batchStepperDuplicateStreak;
            if (batchStepperDuplicateStreak >= 3)
            {
                stopBatchStepper("Preset state & name repeated 3 times (end of list)");
                return;
            }
        }
        else
        {
            batchStepperDuplicateStreak = 0;
            saveCurrentPresetToDisk(detectedName);
            ++batchStepperSavedCount;
        }

        --batchStepperRemaining;
        if (batchStepperRemaining <= 0)
        {
            stopBatchStepper("Reached target preset count");
            return;
        }

        // Step 2: Click the "Next Preset" button in the plugin window
        MacVisionOCR::simulateClickInComponent(*pluginEditorWindow->getEditor(), nextPresetClickPoint);
        lastBatchStepTimeMs = nowMs;
        batchStepWaitingForSettle = true;
    }
    else
    {
        // Wait for plugin to load the next preset and redraw its GUI
        if (nowMs - lastBatchStepTimeMs >= delayMs)
            batchStepWaitingForSettle = false;
    }
}

//==============================================================================
void MainComponent::timerCallback()
{
    ++timerTickCounter;

    // Repaint audio level meter
    repaint(getWidth() - 180, 8, 170, 36);

    if (batchStepperRunning)
    {
        performBatchStepperTick();
        return;
    }

    // Periodic check (every ~360ms = 6 ticks) for plugin state change & auto-save
    if (timerTickCounter % 6 == 0)
    {
        if (auto* plugin = audioEngine.getPluginInstance())
        {
            const uint64_t currentHash = PresetFileWriter::computeStateHash(*plugin);
            if (currentHash != lastObservedStateHash)
            {
                lastObservedStateHash = currentHash;
                stableTicksSinceStateChange = 1;
            }
            else if (stableTicksSinceStateChange > 0)
            {
                ++stableTicksSinceStateChange;

                // Once state has settled for ~360ms after a change, read the preset name
                if (stableTicksSinceStateChange == 2)
                {
                    const bool hasOCRBox = !ocrRegionInEditor.isEmpty();
                    const bool forceOCR = (nameSourceCombo.getSelectedId() == (int)NameSourceMode::VisionOCROnly)
                                       || (nameSourceCombo.getSelectedId() == (int)NameSourceMode::AutoApiThenOCR && hasOCRBox);

                    auto newName = detectCurrentPresetName(forceOCR);
                    if (newName.isNotEmpty())
                        presetNameEditor.setText(newName, juce::dontSendNotification);

                    if (autoSaveOnChangeToggle.getToggleState() && currentHash != lastSavedStateHash)
                    {
                        saveCurrentPresetToDisk(newName);
                    }

                    stableTicksSinceStateChange = 0;
                }
            }
        }
    }
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress('s', juce::ModifierKeys::commandModifier, 0))
    {
        saveCurrentPresetToDisk();
        return true;
    }
    return false;
}

//==============================================================================
void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0b0f17));

    // Top bar background
    g.setColour(juce::Colour(0xff141b26));
    g.fillRect(0, 0, getWidth(), 52);
    g.setColour(juce::Colour(0xff1e293b));
    g.drawLine(0.0f, 52.0f, (float)getWidth(), 52.0f, 1.0f);

    // Stereo output meter in top-right corner
    const float lvlL = audioEngine.getOutputLevelLeft();
    const float lvlR = audioEngine.getOutputLevelRight();
    juce::Rectangle<int> meterArea(getWidth() - 155, 14, 140, 24);
    g.setColour(juce::Colour(0xff090d14));
    g.fillRoundedRectangle(meterArea.toFloat(), 4.0f);

    g.setColour(juce::Colour(0xff10b981));
    g.fillRoundedRectangle((float)meterArea.getX() + 4.0f,
                           (float)meterArea.getY() + 4.0f,
                           juce::jlimit(0.0f, 1.0f, lvlL) * (meterArea.getWidth() - 8.0f),
                           6.0f,
                           2.0f);
    g.fillRoundedRectangle((float)meterArea.getX() + 4.0f,
                           (float)meterArea.getY() + 14.0f,
                           juce::jlimit(0.0f, 1.0f, lvlR) * (meterArea.getWidth() - 8.0f),
                           6.0f,
                           2.0f);

    // Draw 3 column cards
    const int topY = 60;
    const int bottomH = 88;
    const int cardH = getHeight() - topY - bottomH - 8;
    const int col1W = 350;
    const int col2W = 320;
    const int col3X = 12 + col1W + 10 + col2W + 10;
    const int col3W = getWidth() - col3X - 12;

    auto drawCard = [&](juce::Rectangle<int> r, const juce::String& title) {
        g.setColour(juce::Colour(0xff141b26));
        g.fillRoundedRectangle(r.toFloat(), 8.0f);
        g.setColour(juce::Colour(0xff1e293b));
        g.drawRoundedRectangle(r.toFloat(), 8.0f, 1.0f);

        if (title.isNotEmpty())
        {
            g.setColour(juce::Colour(0xffe2e8f0));
            g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
            g.drawText(title, r.getX() + 12, r.getY() + 8, r.getWidth() - 24, 22, juce::Justification::centredLeft);
        }
    };

    drawCard({ 12, topY, col1W, cardH }, "1. VST3 & AudioUnit Plugins");
    drawCard({ 12 + col1W + 10, topY, col2W, cardH }, "");
    drawCard({ col3X, topY, col3W, cardH }, "3. Preset Name Reader (API / OCR) & Exporter");

    // Draw section dividers and labels inside Right Card
    g.setColour(juce::Colour(0xff94a3b8));
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText("Output Directory:", col3X + 14, topY + 32, 200, 18, juce::Justification::centredLeft);
    g.drawText("Instrument / Library Tag & Subfolders:", col3X + 14, topY + 84, 300, 18, juce::Justification::centredLeft);
    g.drawText("Name Detection Mode:", col3X + 14, topY + 162, 200, 18, juce::Justification::centredLeft);
    g.drawText("Preset Name to Save:", col3X + 14, topY + 214, 200, 18, juce::Justification::centredLeft);
    g.drawText("macOS Vision OCR Calibration & Preview:", col3X + 14, topY + 332, 300, 18, juce::Justification::centredLeft);
    g.drawText("Automated GUI Preset Stepper / Ripper:", col3X + 14, topY + 444, 300, 18, juce::Justification::centredLeft);
    g.drawText("Activity & Saved Presets Log:", col3X + 14, topY + 566, 260, 18, juce::Justification::centredLeft);

    // Draw OCR Preview thumbnail box
    juce::Rectangle<int> previewRect(col3X + col3W - 210, topY + 352, 196, 80);
    g.setColour(juce::Colour(0xff090d14));
    g.fillRoundedRectangle(previewRect.toFloat(), 4.0f);
    g.setColour(juce::Colour(0xff334155));
    g.drawRoundedRectangle(previewRect.toFloat(), 4.0f, 1.0f);

    if (lastOCRPreviewImage.isValid())
    {
        g.drawImageWithin(lastOCRPreviewImage,
                          previewRect.getX() + 4,
                          previewRect.getY() + 4,
                          previewRect.getWidth() - 8,
                          previewRect.getHeight() - 8,
                          juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
    }
    else
    {
        g.setColour(juce::Colour(0xff64748b));
        g.setFont(juce::FontOptions(11.0f));
        g.drawFittedText("OCR Crop Preview\n(Select region on plugin GUI)",
                         previewRect.reduced(8),
                         juce::Justification::centred,
                         2);
    }
}

void MainComponent::resized()
{
    // Top Toolbar
    int x = 12;
    const int topBtnY = 10;
    const int topBtnH = 32;

    scanPluginsBtn.setBounds(x, topBtnY, 130, topBtnH); x += 136;
    loadBundleBtn.setBounds(x, topBtnY, 175, topBtnH);  x += 181;
    showEditorBtn.setBounds(x, topBtnY, 130, topBtnH);  x += 136;
    loadPresetBtn.setBounds(x, topBtnY, 185, topBtnH);  x += 191;
    testToneToggle.setBounds(x, topBtnY, 135, topBtnH); x += 140;
    audioSettingsBtn.setBounds(x, topBtnY, 150, topBtnH); x += 158;

    statusBannerLabel.setBounds(x, topBtnY, juce::jmax(100, getWidth() - x - 165), topBtnH);

    const int topY = 60;
    const int bottomH = 88;
    const int cardH = getHeight() - topY - bottomH - 8;
    const int col1W = 350;
    const int col2W = 320;
    const int col2X = 12 + col1W + 10;
    const int col3X = col2X + col2W + 10;
    const int col3W = getWidth() - col3X - 12;

    // Column 1: Plugin Browser
    pluginSearchBox.setBounds(24, topY + 36, col1W - 24, 28);
    formatFilterCombo.setBounds(24, topY + 70, col1W - 24, 26);
    pluginListBox.setBounds(24, topY + 104, col1W - 24, cardH - 152);
    loadSelectedPluginBtn.setBounds(24, topY + cardH - 40, col1W - 24, 32);

    // Column 2: Exposed Plugin Presets
    exposedPresetsTitleLabel.setBounds(col2X + 12, topY + 8, col2W - 24, 22);
    presetSearchBox.setBounds(col2X + 12, topY + 36, col2W - 24, 28);
    exposedPresetListBox.setBounds(col2X + 12, topY + 70, col2W - 24, cardH - 154);
    saveSelectedExposedBtn.setBounds(col2X + 12, topY + cardH - 76, col2W - 24, 30);
    saveAllExposedBtn.setBounds(col2X + 12, topY + cardH - 40, col2W - 24, 32);

    // Column 3: Preset Name Reader, OCR, Auto-Save, UI Stepper
    const int rx = col3X + 14;
    const int rw = col3W - 28;

    outputDirLabel.setBounds(rx, topY + 50, rw - 228, 26);
    browseOutputDirBtn.setBounds(rx + rw - 222, topY + 50, 110, 26);
    revealOutputDirBtn.setBounds(rx + rw - 106, topY + 50, 106, 26);

    // Instrument & Library Tags
    const int tagBtnW = 106;
    tagEditor.setBounds(rx, topY + 104, rw - 2 * tagBtnW - 12, 28);
    manageTagsBtn.setBounds(rx + rw - 2 * tagBtnW - 6, topY + 104, tagBtnW, 28);
    selectTagOCRRegionBtn.setBounds(rx + rw - tagBtnW, topY + 104, tagBtnW, 28);

    const int comboW = 160;
    tagComboBox.setBounds(rx, topY + 134, comboW, 24);
    const int togW = (rw - comboW - 12) / 2;
    saveToTagFolderToggle.setBounds(rx + comboW + 6, topY + 134, togW, 24);
    autoMatchTagToggle.setBounds(rx + comboW + 6 + togW + 6, topY + 134, togW, 24);

    nameSourceCombo.setBounds(rx, topY + 180, rw, 26);

    detectedSourceBadge.setBounds(rx + rw - 180, topY + 214, 180, 18);
    presetNameEditor.setBounds(rx, topY + 232, rw - 96, 30);
    refreshNameBtn.setBounds(rx + rw - 90, topY + 232, 90, 30);

    savePresetNowBtn.setBounds(rx, topY + 268, rw, 32);
    overwriteExistingToggle.setBounds(rx, topY + 304, rw / 2 - 4, 22);
    autoSaveOnChangeToggle.setBounds(rx + rw / 2 + 4, topY + 304, rw / 2 - 4, 22);

    // OCR Calibration
    const int ocrBtnW = juce::jmax(160, rw - 210);
    selectOCRRegionBtn.setBounds(rx, topY + 352, ocrBtnW - 96, 30);
    testOCRBtn.setBounds(rx + ocrBtnW - 90, topY + 352, 90, 30);
    ocrCoordsLabel.setBounds(rx, topY + 386, ocrBtnW, 20);
    tagCoordsLabel.setBounds(rx, topY + 406, ocrBtnW, 20);

    // UI Stepper / Auto-Ripper
    pickNextBtnPointBtn.setBounds(rx, topY + 464, 180, 28);
    testNextClickBtn.setBounds(rx + 186, topY + 464, 90, 28);
    clickCoordsLabel.setBounds(rx + 282, topY + 464, rw - 282, 28);

    stepperCountSlider.setBounds(rx, topY + 498, rw / 2 - 6, 26);
    stepperDelayMsSlider.setBounds(rx + rw / 2 + 6, topY + 498, rw / 2 - 6, 26);
    startStopRipperBtn.setBounds(rx, topY + 530, rw, 30);

    // Activity Log
    const int logTop = topY + 586;
    activityLog.setBounds(rx, logTop, rw, juce::jmax(60, (topY + cardH) - logTop - 10));

    // Bottom MIDI Keyboard
    midiKeyboard.setBounds(12, getHeight() - bottomH, getWidth() - 24, bottomH - 8);
}
