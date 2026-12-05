#include "PresetFileWriter.h"

#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AudioUnit.h>

namespace
{
struct FormatVisitor final : public juce::ExtensionsVisitor
{
    PresetFileWriter::Format detectedFormat = PresetFileWriter::Format::Unknown;
    juce::MemoryBlock vst3PresetData;
    AudioUnit auHandle = nullptr;
    bool fetchVST3Preset = false;

    void visitVST3Client(const VST3Client& client) override
    {
        detectedFormat = PresetFileWriter::Format::VSTPreset;
        if (fetchVST3Preset)
            vst3PresetData = client.getPreset();
    }

    void visitAudioUnitClient(const AudioUnitClient& client) override
    {
        detectedFormat = PresetFileWriter::Format::AUPreset;
        auHandle = client.getAudioUnitHandle();
    }
};

struct LoadVST3PresetVisitor final : public juce::ExtensionsVisitor
{
    const juce::MemoryBlock& presetData;
    bool loaded = false;

    explicit LoadVST3PresetVisitor(const juce::MemoryBlock& data) : presetData(data) {}

    void visitVST3Client(const VST3Client& client) override
    {
        loaded = client.setPreset(presetData);
    }
};
} // namespace

PresetFileWriter::Format PresetFileWriter::getPluginNativeFormat(juce::AudioPluginInstance& plugin)
{
    FormatVisitor visitor;
    plugin.getExtensions(visitor);
    if (visitor.detectedFormat != Format::Unknown)
        return visitor.detectedFormat;

    const auto formatName = plugin.getPluginDescription().pluginFormatName;
    if (formatName.containsIgnoreCase("VST3"))
        return Format::VSTPreset;
    if (formatName.containsIgnoreCase("AudioUnit") || formatName.containsIgnoreCase("AU"))
        return Format::AUPreset;

    return Format::Unknown;
}

juce::String PresetFileWriter::getFormatExtension(Format format)
{
    switch (format)
    {
        case Format::VSTPreset: return ".vstpreset";
        case Format::AUPreset:  return ".aupreset";
        case Format::Unknown:   return ".preset";
    }
    return ".preset";
}

juce::String PresetFileWriter::getFormatDisplayName(Format format)
{
    switch (format)
    {
        case Format::VSTPreset: return "VST3 Preset (.vstpreset)";
        case Format::AUPreset:  return "AudioUnit Preset (.aupreset)";
        case Format::Unknown:   return "Raw State (.preset)";
    }
    return "Raw State";
}

juce::String PresetFileWriter::readPresetNameFromPluginAPI(juce::AudioPluginInstance& plugin)
{
    FormatVisitor visitor;
    plugin.getExtensions(visitor);

    // 1. If AudioUnit, query kAudioUnitProperty_PresentPreset and kAudioUnitProperty_ClassInfo
    if (visitor.auHandle != nullptr)
    {
        AUPreset presentPreset {};
        UInt32 size = sizeof(presentPreset);
        if (AudioUnitGetProperty(visitor.auHandle,
                                 kAudioUnitProperty_PresentPreset,
                                 kAudioUnitScope_Global,
                                 0,
                                 &presentPreset,
                                 &size) == noErr)
        {
            if (presentPreset.presetName != nullptr)
            {
                NSString* nsName = (__bridge NSString*)presentPreset.presetName;
                juce::String name = juce::String::fromUTF8([nsName UTF8String]).trim();
                if (presentPreset.presetNumber < 0)
                    CFRelease(presentPreset.presetName);

                if (name.isNotEmpty() && !name.equalsIgnoreCase("Untitled") && !name.equalsIgnoreCase("Default"))
                    return name;
            }
        }

        // Also check ClassInfo dictionary "name" key
        CFPropertyListRef classInfo = nullptr;
        UInt32 classInfoSize = sizeof(classInfo);
        if (AudioUnitGetProperty(visitor.auHandle,
                                 kAudioUnitProperty_ClassInfo,
                                 kAudioUnitScope_Global,
                                 0,
                                 &classInfo,
                                 &classInfoSize) == noErr && classInfo != nullptr)
        {
            juce::String classPresetName;
            if (CFGetTypeID(classInfo) == CFDictionaryGetTypeID())
            {
                auto dict = static_cast<CFDictionaryRef>(classInfo);
                CFTypeRef nameVal = CFDictionaryGetValue(dict, CFSTR(kAUPresetNameKey));
                if (nameVal != nullptr && CFGetTypeID(nameVal) == CFStringGetTypeID())
                {
                    NSString* nsStr = (__bridge NSString*)static_cast<CFStringRef>(nameVal);
                    classPresetName = juce::String::fromUTF8([nsStr UTF8String]).trim();
                }
            }
            CFRelease(classInfo);

            if (classPresetName.isNotEmpty() && !classPresetName.equalsIgnoreCase("Untitled"))
                return classPresetName;
        }
    }

    // 2. Standard JUCE program list (works for VST3 IUnitInfo & AU factory presets)
    const int numPrograms = plugin.getNumPrograms();
    const int currentProgram = plugin.getCurrentProgram();
    if (numPrograms > 0 && juce::isPositiveAndBelow(currentProgram, numPrograms))
    {
        auto progName = plugin.getProgramName(currentProgram).trim();
        if (progName.isNotEmpty())
            return progName;
    }

    // 3. Check VST3 parameters for a Program Change / Preset parameter
    for (auto* param : plugin.getParameters())
    {
        if (param == nullptr)
            continue;

        const auto paramName = param->getName(64);
        if (paramName.equalsIgnoreCase("Program") || paramName.equalsIgnoreCase("Preset")
            || paramName.containsIgnoreCase("Program Change"))
        {
            auto valText = param->getCurrentValueAsText().trim();
            if (valText.isNotEmpty() && !valText.containsOnly("0123456789.%+- "))
                return valText;
        }
    }

    return {};
}

juce::Array<ExposedPresetInfo> PresetFileWriter::getExposedPresets(juce::AudioPluginInstance& plugin)
{
    juce::Array<ExposedPresetInfo> results;

    FormatVisitor visitor;
    plugin.getExtensions(visitor);

    // Check AU Factory Presets directly first if AudioUnit
    if (visitor.auHandle != nullptr)
    {
        CFArrayRef factoryPresets = nullptr;
        UInt32 sz = sizeof(factoryPresets);
        if (AudioUnitGetProperty(visitor.auHandle,
                                 kAudioUnitProperty_FactoryPresets,
                                 kAudioUnitScope_Global,
                                 0,
                                 &factoryPresets,
                                 &sz) == noErr && factoryPresets != nullptr)
        {
            const CFIndex count = CFArrayGetCount(factoryPresets);
            for (CFIndex i = 0; i < count; ++i)
            {
                const auto* preset = static_cast<const AUPreset*>(CFArrayGetValueAtIndex(factoryPresets, i));
                if (preset != nullptr && preset->presetName != nullptr)
                {
                    NSString* nsName = (__bridge NSString*)preset->presetName;
                    ExposedPresetInfo info;
                    info.index = static_cast<int>(i);
                    info.name = juce::String::fromUTF8([nsName UTF8String]).trim();
                    info.isAUFactoryPreset = true;
                    info.auPresetNumber = static_cast<int>(preset->presetNumber);
                    if (info.name.isEmpty())
                        info.name = "Preset " + juce::String(i + 1);
                    results.add(info);
                }
            }
            CFRelease(factoryPresets);
        }
    }

    if (results.isEmpty())
    {
        const int numPrograms = plugin.getNumPrograms();
        for (int i = 0; i < numPrograms; ++i)
        {
            ExposedPresetInfo info;
            info.index = i;
            info.name = plugin.getProgramName(i).trim();
            if (info.name.isEmpty())
                info.name = "Program " + juce::String(i + 1);
            results.add(info);
        }
    }

    return results;
}

bool PresetFileWriter::selectExposedPreset(juce::AudioPluginInstance& plugin, const ExposedPresetInfo& preset)
{
    FormatVisitor visitor;
    plugin.getExtensions(visitor);

    if (preset.isAUFactoryPreset && visitor.auHandle != nullptr)
    {
        AUPreset auPreset {};
        auPreset.presetNumber = preset.auPresetNumber;
        NSString* nsName = [NSString stringWithUTF8String:preset.name.toRawUTF8()];
        auPreset.presetName = (__bridge CFStringRef)nsName;

        OSStatus err = AudioUnitSetProperty(visitor.auHandle,
                                            kAudioUnitProperty_PresentPreset,
                                            kAudioUnitScope_Global,
                                            0,
                                            &auPreset,
                                            sizeof(auPreset));
        if (err == noErr)
        {
            // Notify AU listeners of parameter/state change
            AudioUnitParameter changedUnit {};
            changedUnit.mAudioUnit = visitor.auHandle;
            changedUnit.mParameterID = kAUParameterListener_AnyParameter;
            AUParameterListenerNotify(nullptr, nullptr, &changedUnit);
            return true;
        }
    }

    if (juce::isPositiveAndBelow(preset.index, plugin.getNumPrograms()))
    {
        plugin.setCurrentProgram(preset.index);
        return true;
    }

    return false;
}

juce::String PresetFileWriter::sanitizePresetFilename(const juce::String& rawName)
{
    juce::String cleaned = rawName.trim();

    // Remove control characters and replace illegal filename chars
    cleaned = cleaned.replaceCharacters("/\\:*?\"<>|\r\n\t", "____________");

    // Collapse multiple spaces or underscores
    while (cleaned.contains("  "))
        cleaned = cleaned.replace("  ", " ");

    cleaned = cleaned.trimCharactersAtStart(". _-").trimCharactersAtEnd(". ");

    if (cleaned.isEmpty())
        cleaned = "Untitled Preset";

    if (cleaned.length() > 120)
        cleaned = cleaned.substring(0, 120).trim();

    return cleaned;
}

PresetSaveResult PresetFileWriter::savePreset(juce::AudioPluginInstance& plugin,
                                              const juce::File& targetDirectory,
                                              const juce::String& presetName,
                                              bool overwriteExisting)
{
    PresetSaveResult result;

    if (!targetDirectory.exists())
    {
        auto createRes = targetDirectory.createDirectory();
        if (createRes.failed())
        {
            result.errorMessage = "Could not create directory: " + createRes.getErrorMessage();
            return result;
        }
    }

    FormatVisitor visitor;
    visitor.fetchVST3Preset = true;
    plugin.getExtensions(visitor);

    const auto format = visitor.detectedFormat;
    const auto ext = getFormatExtension(format);
    const auto safeName = sanitizePresetFilename(presetName);

    juce::File targetFile = targetDirectory.getChildFile(safeName + ext);
    if (!overwriteExisting && targetFile.exists())
        targetFile = targetDirectory.getNonexistentChildFile(safeName, ext, false);

    if (format == Format::VSTPreset)
    {
        if (visitor.vst3PresetData.isEmpty())
        {
            result.errorMessage = "VST3 plugin returned empty preset data.";
            return result;
        }

        if (!targetFile.replaceWithData(visitor.vst3PresetData.getData(), visitor.vst3PresetData.getSize()))
        {
            result.errorMessage = "Failed to write .vstpreset file to disk: " + targetFile.getFullPathName();
            return result;
        }

        result.success = true;
        result.savedFile = targetFile;
        return result;
    }
    else if (format == Format::AUPreset && visitor.auHandle != nullptr)
    {
        CFPropertyListRef classInfo = nullptr;
        UInt32 size = sizeof(classInfo);
        OSStatus status = AudioUnitGetProperty(visitor.auHandle,
                                               kAudioUnitProperty_ClassInfo,
                                               kAudioUnitScope_Global,
                                               0,
                                               &classInfo,
                                               &size);
        if (status != noErr || classInfo == nullptr)
        {
            result.errorMessage = "AudioUnit failed to provide kAudioUnitProperty_ClassInfo (OSStatus " + juce::String((int)status) + ").";
            return result;
        }

        if (CFGetTypeID(classInfo) != CFDictionaryGetTypeID())
        {
            CFRelease(classInfo);
            result.errorMessage = "AudioUnit ClassInfo is not a CFDictionary.";
            return result;
        }

        CFMutableDictionaryRef mutableDict = CFDictionaryCreateMutableCopy(
            kCFAllocatorDefault, 0, static_cast<CFDictionaryRef>(classInfo));
        CFRelease(classInfo);

        NSString* nsPresetName = [NSString stringWithUTF8String:safeName.toRawUTF8()];
        CFDictionarySetValue(mutableDict, CFSTR(kAUPresetNameKey), (__bridge CFStringRef)nsPresetName);

        NSError* error = nil;
        NSData* xmlData = [NSPropertyListSerialization dataWithPropertyList:(__bridge id)mutableDict
                                                                     format:NSPropertyListXMLFormat_v1_0
                                                                    options:0
                                                                      error:&error];
        CFRelease(mutableDict);

        if (xmlData == nil || error != nil)
        {
            result.errorMessage = "Failed to serialize .aupreset XML plist.";
            return result;
        }

        if (!targetFile.replaceWithData([xmlData bytes], [xmlData length]))
        {
            result.errorMessage = "Failed to write .aupreset file to disk: " + targetFile.getFullPathName();
            return result;
        }

        result.success = true;
        result.savedFile = targetFile;
        return result;
    }
    else
    {
        // Fallback: save raw state information
        juce::MemoryBlock rawState;
        plugin.getStateInformation(rawState);
        if (rawState.isEmpty())
        {
            result.errorMessage = "Plugin returned empty state.";
            return result;
        }

        if (!targetFile.replaceWithData(rawState.getData(), rawState.getSize()))
        {
            result.errorMessage = "Failed to write preset file to disk.";
            return result;
        }

        result.success = true;
        result.savedFile = targetFile;
        return result;
    }
}

juce::Result PresetFileWriter::loadPresetFile(juce::AudioPluginInstance& plugin,
                                              const juce::File& presetFile)
{
    if (!presetFile.existsAsFile())
        return juce::Result::fail("Preset file does not exist: " + presetFile.getFullPathName());

    juce::MemoryBlock fileData;
    if (!presetFile.loadFileAsData(fileData) || fileData.isEmpty())
        return juce::Result::fail("Could not read preset file data.");

    FormatVisitor visitor;
    plugin.getExtensions(visitor);

    if (visitor.detectedFormat == Format::VSTPreset && presetFile.hasFileExtension(".vstpreset"))
    {
        LoadVST3PresetVisitor loadVisitor(fileData);
        plugin.getExtensions(loadVisitor);
        if (loadVisitor.loaded)
            return juce::Result::ok();
        return juce::Result::fail("VST3 plugin rejected the .vstpreset file.");
    }
    else if (visitor.detectedFormat == Format::AUPreset && visitor.auHandle != nullptr && presetFile.hasFileExtension(".aupreset"))
    {
        NSData* nsData = [NSData dataWithBytes:fileData.getData() length:fileData.getSize()];
        NSError* error = nil;
        id plist = [NSPropertyListSerialization propertyListWithData:nsData
                                                             options:NSPropertyListImmutable
                                                              format:nullptr
                                                               error:&error];
        if (plist == nil || error != nil || ![plist isKindOfClass:[NSDictionary class]])
            return juce::Result::fail("Invalid .aupreset XML/binary property list.");

        CFPropertyListRef cfPlist = (__bridge CFPropertyListRef)plist;
        OSStatus status = AudioUnitSetProperty(visitor.auHandle,
                                               kAudioUnitProperty_ClassInfo,
                                               kAudioUnitScope_Global,
                                               0,
                                               &cfPlist,
                                               sizeof(cfPlist));
        if (status != noErr)
            return juce::Result::fail("AudioUnit rejected ClassInfo (OSStatus " + juce::String((int)status) + ").");

        AudioUnitParameter changedUnit {};
        changedUnit.mAudioUnit = visitor.auHandle;
        changedUnit.mParameterID = kAUParameterListener_AnyParameter;
        AUParameterListenerNotify(nullptr, nullptr, &changedUnit);
        return juce::Result::ok();
    }

    plugin.setStateInformation(fileData.getData(), (int)fileData.getSize());
    return juce::Result::ok();
}

uint64_t PresetFileWriter::computeStateHash(juce::AudioPluginInstance& plugin)
{
    juce::MemoryBlock data;
    plugin.getStateInformation(data);

    // FNV-1a 64-bit hash
    uint64_t hash = 14695981039346656037ULL;
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t len = data.getSize();
    for (size_t i = 0; i < len; ++i)
    {
        hash ^= static_cast<uint64_t>(bytes[i]);
        hash *= 1099511628211ULL;
    }
    return hash;
}
