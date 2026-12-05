#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

class TagManager
{
public:
    TagManager();

    const juce::StringArray& getTags() const noexcept { return tags; }
    void addTag(const juce::String& newTag);
    void removeTag(int index);
    void resetToDefaults();

    /** Checks text (e.g. recognized preset name) against all known tags and returns the best matching tag, or empty string. */
    juce::String detectTagFromText(const juce::String& text) const;

    void load();
    void save();

    static juce::File getTagsConfigFile();
    static juce::StringArray getDefaultTags();

    std::function<void()> onTagsChanged;

private:
    juce::StringArray tags;
};

class TagManagerComponent : public juce::Component,
                            public juce::ListBoxModel
{
public:
    explicit TagManagerComponent(TagManager& tagManager);
    ~TagManagerComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

private:
    void addNewTagFromEditor();
    void deleteSelectedTag();

    TagManager& tagManager;
    juce::ListBox tagListBox;
    juce::TextEditor newTagEditor;
    juce::TextButton addTagBtn { "+ Add Tag" };
    juce::TextButton removeTagBtn { "Delete Selected" };
    juce::TextButton resetDefaultsBtn { "Reset to Defaults" };
    juce::Label headerLabel;
    juce::Label hintLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TagManagerComponent)
};
