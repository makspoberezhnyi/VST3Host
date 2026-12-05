#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

struct OCRResult
{
    bool success = false;
    juce::String recognizedText;
    juce::Image capturedPreview;
    juce::String errorMessage;
};

class MacVisionOCR
{
public:
    /** Captures a rectangular area of the given component (or its native NSWindow)
        and runs Apple Vision VNRecognizeTextRequest on the cropped image. */
    static OCRResult recognizeTextInComponent(juce::Component& targetComponent,
                                              juce::Rectangle<int> cropAreaInComponent);

    /** Captures a full snapshot of the given component's native NSWindow content. */
    static juce::Image captureComponentImage(juce::Component& targetComponent,
                                             juce::Rectangle<int> cropAreaInComponent);

    /** Simulates a left mouse click at localPoint inside targetComponent's NSWindow. */
    static bool simulateClickInComponent(juce::Component& targetComponent,
                                         juce::Point<int> localPoint);
};
