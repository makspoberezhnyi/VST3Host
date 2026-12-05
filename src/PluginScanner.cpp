#include "PluginScanner.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

namespace
{
juce::String osTypeToJuceString(OSType type) noexcept
{
    const juce::juce_wchar s[4] = {
        (juce::juce_wchar)((type >> 24) & 0xff),
        (juce::juce_wchar)((type >> 16) & 0xff),
        (juce::juce_wchar)((type >> 8) & 0xff),
        (juce::juce_wchar)(type & 0xff)
    };
    return juce::String(s, 4);
}

juce::String createAUIdentifier(const AudioComponentDescription& desc)
{
    juce::String s("AudioUnit:");

    if (desc.componentType == kAudioUnitType_MusicDevice)
        s << "Synths/";
    else if (desc.componentType == kAudioUnitType_MusicEffect
             || desc.componentType == kAudioUnitType_Effect)
        s << "Effects/";
    else if (desc.componentType == kAudioUnitType_Generator)
        s << "Generators/";
    else if (desc.componentType == kAudioUnitType_Panner)
        s << "Panners/";
    else if (desc.componentType == kAudioUnitType_Mixer)
        s << "Mixers/";
    else if (desc.componentType == kAudioUnitType_MIDIProcessor)
        s << "MidiEffects/";

    s << osTypeToJuceString(desc.componentType) << ","
      << osTypeToJuceString(desc.componentSubType) << ","
      << osTypeToJuceString(desc.componentManufacturer);

    return s;
}

juce::String getAUCategory(OSType type)
{
    switch (type)
    {
        case kAudioUnitType_Effect:
        case kAudioUnitType_MusicEffect:   return "Effect";
        case kAudioUnitType_MusicDevice:   return "Synth";
        case kAudioUnitType_Generator:     return "Generator";
        case kAudioUnitType_Panner:        return "Panner";
        case kAudioUnitType_Mixer:         return "Mixer";
        case kAudioUnitType_MIDIProcessor: return "MidiEffects";
        default:                           return "Effect";
    }
}
} // namespace

PluginScanner::PluginScanner()
    : juce::Thread("PluginScannerThread")
{
    formatManager.addDefaultFormats();
    loadPluginList();
}

PluginScanner::~PluginScanner()
{
    stopScan();
    savePluginList();
}

juce::File PluginScanner::getAppDataDir() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("Application Support")
                   .getChildFile("VST3PresetHost");
    if (!dir.exists())
        dir.createDirectory();
    return dir;
}

juce::File PluginScanner::getPluginListFile() const
{
    return getAppDataDir().getChildFile("KnownPlugins.xml");
}

juce::File PluginScanner::getDeadMansPedalFile() const
{
    return getAppDataDir().getChildFile("DeadMansPedal.txt");
}

void PluginScanner::savePluginList()
{
    if (auto xml = knownPluginList.createXml())
        xml->writeTo(getPluginListFile());
}

void PluginScanner::loadPluginList()
{
    auto file = getPluginListFile();
    if (file.existsAsFile())
    {
        if (auto xml = juce::XmlDocument::parse(file))
            knownPluginList.recreateFromXml(*xml);
    }
    knownPluginList.sort(juce::KnownPluginList::sortAlphabetically, true);
}

juce::OwnedArray<juce::PluginDescription> PluginScanner::scanSinglePluginFile(const juce::File& fileOrBundle)
{
    juce::OwnedArray<juce::PluginDescription> found;
    const auto path = fileOrBundle.getFullPathName();

    for (auto* format : formatManager.getFormats())
    {
        if (format->fileMightContainThisPluginType(path))
        {
            format->findAllTypesForFile(found, path);
            for (auto* desc : found)
                knownPluginList.addType(*desc);
        }
    }

    knownPluginList.sort(juce::KnownPluginList::sortAlphabetically, true);

    if (!found.isEmpty())
        savePluginList();

    return found;
}

void PluginScanner::startDefaultScan()
{
    stopScan();
    startThread(juce::Thread::Priority::normal);
}

void PluginScanner::stopScan()
{
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        waitForThreadToExit(4000);
    }
}

void PluginScanner::run()
{
    // 1. Fast-scan VST3 directories without loading binary code unless moduleinfo.json is present
    juce::Array<juce::File> vst3Dirs {
        juce::File("/Library/Audio/Plug-Ins/VST3"),
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Audio/Plug-Ins/VST3")
    };

    juce::AudioPluginFormat* vst3Format = nullptr;
    for (auto* f : formatManager.getFormats())
        if (f->getName().containsIgnoreCase("VST3"))
            vst3Format = f;

    juce::Array<juce::File> vst3Bundles;
    for (const auto& dir : vst3Dirs)
    {
        if (dir.isDirectory())
            dir.findChildFiles(vst3Bundles, juce::File::findDirectories, true, "*.vst3");
    }

    for (int i = 0; i < vst3Bundles.size() && !threadShouldExit(); ++i)
    {
        const auto& bundle = vst3Bundles.getReference(i);
        {
            const juce::ScopedLock sl(progressLock);
            currentProgress = (float)i / (float)juce::jmax(1, vst3Bundles.size() * 2);
            currentScannedName = "VST3: " + bundle.getFileName();
            scanJustFinished = false;
        }
        triggerAsyncUpdate();

        // Check if moduleinfo.json exists for zero-binary-load JUCE description parsing
        const auto modInfo1 = bundle.getChildFile("Contents/Resources/moduleinfo.json");
        const auto modInfo2 = bundle.getChildFile("Contents/moduleinfo.json");

        bool addedViaModuleInfo = false;
        if (vst3Format != nullptr && (modInfo1.existsAsFile() || modInfo2.existsAsFile()))
        {
            juce::OwnedArray<juce::PluginDescription> found;
            vst3Format->findAllTypesForFile(found, bundle.getFullPathName());
            for (auto* d : found)
            {
                knownPluginList.addType(*d);
                addedViaModuleInfo = true;
            }
        }

        if (!addedViaModuleInfo)
        {
            // Create a lightweight placeholder description from Info.plist; full VST3 class ID is resolved on-demand when loaded
            juce::PluginDescription desc;
            desc.pluginFormatName = "VST3";
            desc.fileOrIdentifier = bundle.getFullPathName();
            desc.name = bundle.getFileNameWithoutExtension();
            desc.descriptiveName = desc.name;
            desc.manufacturerName = "VST3 Plugin";
            desc.category = "Effect";
            desc.isInstrument = false;
            desc.uniqueId = 0;
            desc.deprecatedUid = 0;
            desc.lastFileModTime = bundle.getLastModificationTime();
            desc.lastInfoUpdateTime = juce::Time::getCurrentTime();

            const auto plistFile = bundle.getChildFile("Contents/Info.plist");
            if (plistFile.existsAsFile())
            {
                if (auto xml = juce::XmlDocument::parse(plistFile))
                {
                    if (auto* dict = xml->getChildByName("dict"))
                    {
                        for (int c = 0; c < dict->getNumChildElements() - 1; ++c)
                        {
                            auto* k = dict->getChildElement(c);
                            auto* v = dict->getChildElement(c + 1);
                            if (k != nullptr && v != nullptr && k->hasTagName("key"))
                            {
                                auto keyText = k->getAllSubText().trim();
                                if (keyText == "CFBundleName" && v->getAllSubText().trim().isNotEmpty())
                                    desc.name = v->getAllSubText().trim();
                                else if (keyText == "CFBundleGetInfoString" && v->getAllSubText().trim().isNotEmpty())
                                    desc.manufacturerName = v->getAllSubText().trim();
                                else if (keyText == "CFBundleShortVersionString")
                                    desc.version = v->getAllSubText().trim();
                            }
                        }
                    }
                }
            }

            knownPluginList.addType(desc);
        }
    }

    // 2. Fast-scan all registered macOS AudioUnits via AudioComponent registry (no binary loading needed!)
    AudioComponent comp = nullptr;
    int auCount = 0;
    while (!threadShouldExit())
    {
        AudioComponentDescription acDesc {};
        comp = AudioComponentFindNext(comp, &acDesc);
        if (comp == nullptr)
            break;

        if (AudioComponentGetDescription(comp, &acDesc) != noErr)
            continue;

        if (acDesc.componentType != kAudioUnitType_MusicDevice
            && acDesc.componentType != kAudioUnitType_MusicEffect
            && acDesc.componentType != kAudioUnitType_Effect
            && acDesc.componentType != kAudioUnitType_Generator
            && acDesc.componentType != kAudioUnitType_MIDIProcessor)
        {
            continue;
        }

        CFStringRef cfName = nullptr;
        juce::String fullName;
        if (AudioComponentCopyName(comp, &cfName) == noErr && cfName != nullptr)
        {
            fullName = juce::String::fromCFString(cfName);
            CFRelease(cfName);
        }

        juce::String manufacturer = "AudioUnit";
        juce::String pluginName = fullName;
        if (fullName.containsChar(':'))
        {
            manufacturer = fullName.upToFirstOccurrenceOf(":", false, false).trim();
            pluginName = fullName.fromFirstOccurrenceOf(":", false, false).trim();
        }

        if (pluginName.isEmpty())
            continue;

        UInt32 versionNum = 0;
        juce::String versionStr = "1.0";
        if (AudioComponentGetVersion(comp, &versionNum) == noErr)
        {
            versionStr = juce::String((int)(versionNum >> 16)) + "."
                       + juce::String((int)((versionNum >> 8) & 0xff)) + "."
                       + juce::String((int)(versionNum & 0xff));
        }

        juce::PluginDescription desc;
        desc.pluginFormatName = "AudioUnit";
        desc.name = pluginName;
        desc.descriptiveName = pluginName;
        desc.manufacturerName = manufacturer;
        desc.version = versionStr;
        desc.category = getAUCategory(acDesc.componentType);
        desc.isInstrument = (acDesc.componentType == kAudioUnitType_MusicDevice);
        desc.fileOrIdentifier = createAUIdentifier(acDesc);
        desc.uniqueId = desc.deprecatedUid = ((int)acDesc.componentType)
                                           ^ ((int)acDesc.componentSubType)
                                           ^ ((int)acDesc.componentManufacturer);
        desc.numInputChannels = desc.isInstrument ? 0 : 2;
        desc.numOutputChannels = 2;
        desc.lastInfoUpdateTime = juce::Time::getCurrentTime();

        knownPluginList.addType(desc);
        ++auCount;
    }

    knownPluginList.sort(juce::KnownPluginList::sortAlphabetically, true);
    savePluginList();
    getDeadMansPedalFile().deleteFile();

    {
        const juce::ScopedLock sl(progressLock);
        currentProgress = 1.0f;
        currentScannedName = "Scan complete";
        scanJustFinished = true;
    }
    triggerAsyncUpdate();
}

void PluginScanner::handleAsyncUpdate()
{
    float prog = 0.0f;
    juce::String name;
    bool finished = false;

    {
        const juce::ScopedLock sl(progressLock);
        prog = currentProgress;
        name = currentScannedName;
        finished = scanJustFinished;
        scanJustFinished = false;
    }

    if (onScanProgress)
        onScanProgress(prog, name);

    if (finished && onScanFinished)
        onScanFinished();
}
