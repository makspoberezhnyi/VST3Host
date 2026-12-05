#include "TagManager.h"

namespace
{
void styleDialogBtn(juce::TextButton& btn, juce::Colour bg)
{
    btn.setColour(juce::TextButton::buttonColourId, bg);
    btn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    btn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
}
} // namespace

TagManager::TagManager()
{
    load();
}

juce::StringArray TagManager::getDefaultTags()
{
    return {
        "Piano",
        "Electric Piano",
        "Keys",
        "Organ",
        "Bass",
        "Sub Bass",
        "Pad",
        "Lead",
        "Pluck",
        "Arp",
        "Strings",
        "Brass",
        "Woodwinds",
        "Synth",
        "Guitar",
        "Drums",
        "Percussion",
        "FX",
        "Choir",
        "Vocal",
        "Bells",
        "Mallets",
        "Atmosphere",
        "Factory"
    };
}

juce::File TagManager::getTagsConfigFile()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("Application Support")
                   .getChildFile("VST3PresetHost");
    if (!dir.exists())
        dir.createDirectory();

    return dir.getChildFile("InstrumentTags.txt");
}

void TagManager::load()
{
    tags.clear();
    auto file = getTagsConfigFile();
    if (file.existsAsFile())
    {
        juce::StringArray lines;
        file.readLines(lines);
        for (auto& line : lines)
        {
            auto trimmed = line.trim();
            if (trimmed.isNotEmpty() && !tags.contains(trimmed, true))
                tags.add(trimmed);
        }
    }

    if (tags.isEmpty())
    {
        tags = getDefaultTags();
        save();
    }
}

void TagManager::save()
{
    auto file = getTagsConfigFile();
    file.replaceWithText(tags.joinIntoString("\n"));
}

void TagManager::addTag(const juce::String& newTag)
{
    auto trimmed = newTag.trim();
    if (trimmed.isNotEmpty() && !tags.contains(trimmed, true))
    {
        tags.add(trimmed);
        save();
        if (onTagsChanged)
            onTagsChanged();
    }
}

void TagManager::removeTag(int index)
{
    if (juce::isPositiveAndBelow(index, tags.size()))
    {
        tags.remove(index);
        save();
        if (onTagsChanged)
            onTagsChanged();
    }
}

void TagManager::resetToDefaults()
{
    tags = getDefaultTags();
    save();
    if (onTagsChanged)
        onTagsChanged();
}

juce::String TagManager::detectTagFromText(const juce::String& text) const
{
    if (text.isEmpty() || tags.isEmpty())
        return {};

    const auto lowerText = text.toLowerCase();

    // Sort matching candidates by length descending so "Electric Piano" matches before "Piano"
    juce::StringArray sortedTags = tags;
    sortedTags.sort(true);
    std::stable_sort(sortedTags.begin(), sortedTags.end(), [](const juce::String& a, const juce::String& b) {
        return a.length() > b.length();
    });

    for (const auto& tag : sortedTags)
    {
        const auto tagLower = tag.toLowerCase();
        int pos = 0;
        while ((pos = lowerText.indexOf(pos, tagLower)) >= 0)
        {
            // Verify word boundary or clean delimiter
            bool startOk = (pos == 0) || !juce::CharacterFunctions::isLetterOrDigit(lowerText[pos - 1]);
            int endIdx = pos + tagLower.length();
            bool endOk = (endIdx >= lowerText.length()) || !juce::CharacterFunctions::isLetterOrDigit(lowerText[endIdx]);

            if (startOk && endOk)
                return tag;

            pos += 1;
        }
    }

    return {};
}

//==============================================================================
TagManagerComponent::TagManagerComponent(TagManager& tm)
    : tagManager(tm)
{
    headerLabel.setText("Instrument & Library OCR Tags", juce::dontSendNotification);
    headerLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    headerLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(headerLabel);

    hintLabel.setText("Presets will be automatically saved into subfolders matching these tags/libraries.",
                      juce::dontSendNotification);
    hintLabel.setFont(juce::FontOptions(12.0f));
    hintLabel.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    addAndMakeVisible(hintLabel);

    newTagEditor.setTextToShowWhenEmpty("Enter new tag or library name...", juce::Colour(0xff64748b));
    newTagEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0b0f17));
    newTagEditor.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    newTagEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff334155));
    newTagEditor.onReturnKey = [this] { addNewTagFromEditor(); };
    addAndMakeVisible(newTagEditor);

    styleDialogBtn(addTagBtn, juce::Colour(0xff0284c7));
    addTagBtn.onClick = [this] { addNewTagFromEditor(); };
    addAndMakeVisible(addTagBtn);

    styleDialogBtn(removeTagBtn, juce::Colour(0xffdc2626));
    removeTagBtn.onClick = [this] { deleteSelectedTag(); };
    addAndMakeVisible(removeTagBtn);

    styleDialogBtn(resetDefaultsBtn, juce::Colour(0xff334155));
    resetDefaultsBtn.onClick = [this] {
        tagManager.resetToDefaults();
        tagListBox.updateContent();
        tagListBox.repaint();
    };
    addAndMakeVisible(resetDefaultsBtn);

    tagListBox.setModel(this);
    tagListBox.setRowHeight(32);
    tagListBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff0f141d));
    tagListBox.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff1e293b));
    addAndMakeVisible(tagListBox);

    setSize(480, 480);
}

void TagManagerComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff141820));
}

void TagManagerComponent::resized()
{
    const int pad = 16;
    headerLabel.setBounds(pad, pad, getWidth() - 2 * pad, 24);
    hintLabel.setBounds(pad, pad + 26, getWidth() - 2 * pad, 18);

    const int inputY = pad + 52;
    newTagEditor.setBounds(pad, inputY, getWidth() - 2 * pad - 100, 32);
    addTagBtn.setBounds(getWidth() - pad - 92, inputY, 92, 32);

    const int bottomH = 34;
    const int bottomY = getHeight() - pad - bottomH;

    removeTagBtn.setBounds(pad, bottomY, 130, bottomH);
    resetDefaultsBtn.setBounds(getWidth() - pad - 140, bottomY, 140, bottomH);

    const int listY = inputY + 40;
    const int listH = bottomY - listY - 12;
    tagListBox.setBounds(pad, listY, getWidth() - 2 * pad, listH);
}

void TagManagerComponent::visibilityChanged()
{
    if (isVisible())
        newTagEditor.grabKeyboardFocus();
}

int TagManagerComponent::getNumRows()
{
    return tagManager.getTags().size();
}

void TagManagerComponent::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    if (!juce::isPositiveAndBelow(rowNumber, tagManager.getTags().size()))
        return;

    if (rowIsSelected)
        g.fillAll(juce::Colour(0xff1e3a8a));
    else if (rowNumber % 2 == 1)
        g.fillAll(juce::Colour(0xff131924));

    // Tag icon pill
    juce::Rectangle<int> pill(8, (height - 20) / 2, 20, 20);
    g.setColour(juce::Colour(0xff38bdf8));
    g.fillRoundedRectangle(pill.toFloat(), 4.0f);
    g.setColour(juce::Colour(0xff082f49));
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("#", pill, juce::Justification::centred, false);

    // Tag name
    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(14.0f));
    g.drawText(tagManager.getTags()[rowNumber], 36, 0, width - 44, height, juce::Justification::centredLeft, true);
}

void TagManagerComponent::listBoxItemClicked(int, const juce::MouseEvent&)
{
}

void TagManagerComponent::addNewTagFromEditor()
{
    auto text = newTagEditor.getText().trim();
    if (text.isNotEmpty())
    {
        tagManager.addTag(text);
        newTagEditor.clear();
        tagListBox.updateContent();
        tagListBox.repaint();
    }
}

void TagManagerComponent::deleteSelectedTag()
{
    int row = tagListBox.getSelectedRow();
    if (row >= 0)
    {
        tagManager.removeTag(row);
        tagListBox.updateContent();
        tagListBox.repaint();
    }
}
