cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS deployment version" FORCE)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target architectures" FORCE)

project(VST3PresetHost VERSION 1.1.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

add_subdirectory(external/JUCE)

juce_add_gui_app(VST3PresetHost
    PRODUCT_NAME "VST3 & AU Preset Host"
    COMPANY_NAME "PresetHost"
    BUNDLE_ID "com.presethost.vst3aupresethost"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Audio input is used for processing live audio through effect plugins."
    PLIST_TO_MERGE "<plist><dict><key>LSMinimumSystemVersion</key><string>10.15</string></dict></plist>"
)

target_sources(VST3PresetHost
    PRIVATE
        src/Main.cpp
        src/MainComponent.h
        src/MainComponent.cpp
        src/HostAudioEngine.h
        src/HostAudioEngine.cpp
        src/PluginScanner.h
        src/PluginScanner.cpp
        src/PresetFileWriter.h
        src/PresetFileWriter.mm
        src/MacVisionOCR.h
        src/MacVisionOCR.mm
        src/PluginWindowOverlay.h
        src/PluginWindowOverlay.mm
        src/TagManager.h
        src/TagManager.cpp
)

target_compile_definitions(VST3PresetHost
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=1
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:VST3PresetHost,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:VST3PresetHost,JUCE_VERSION>"
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

set_source_files_properties(
    src/PresetFileWriter.mm
    src/MacVisionOCR.mm
    src/PluginWindowOverlay.mm
    PROPERTIES
    COMPILE_FLAGS "-fobjc-arc"
)

target_link_libraries(VST3PresetHost
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        "-framework Cocoa"
        "-framework Vision"
        "-framework QuartzCore"
        "-framework CoreGraphics"
        "-framework AudioToolbox"
        "-framework AudioUnit"
        "-framework CoreAudio"
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)
