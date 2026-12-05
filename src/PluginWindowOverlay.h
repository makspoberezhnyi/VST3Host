#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

class PluginWindowOverlay
{
public:
    PluginWindowOverlay();
    ~PluginWindowOverlay();

    /** Starts interactive drag selection of an OCR bounding box over targetComponent's NSWindow. */
    void beginSelectingOCRRegion(juce::Component& targetComponent,
                                 juce::Rectangle<int> currentRegion,
                                 juce::Rectangle<int> currentTagRegion,
                                 juce::Point<int> currentClickPoint,
                                 std::function<void(juce::Rectangle<int>)> onRegionPicked);

    /** Starts interactive drag selection of an OCR bounding box for Instrument / Library Tag over targetComponent's NSWindow. */
    void beginSelectingTagOCRRegion(juce::Component& targetComponent,
                                    juce::Rectangle<int> currentRegion,
                                    juce::Rectangle<int> currentTagRegion,
                                    juce::Point<int> currentClickPoint,
                                    std::function<void(juce::Rectangle<int>)> onRegionPicked);

    /** Starts interactive point selection ("Next Preset" button) over targetComponent's NSWindow. */
    void beginSelectingClickPoint(juce::Component& targetComponent,
                                  juce::Rectangle<int> currentRegion,
                                  juce::Rectangle<int> currentTagRegion,
                                  juce::Point<int> currentClickPoint,
                                  std::function<void(juce::Point<int>)> onPointPicked);

    /** Closes any active interactive overlay window. */
    void dismiss();

    bool isActive() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
