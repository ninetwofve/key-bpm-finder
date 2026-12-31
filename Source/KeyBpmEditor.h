#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "KeyBpmProcessor.h"

class KeyBpmEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit KeyBpmEditor (KeyBpmProcessor&);
    ~KeyBpmEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    class FileJob;
    void timerCallback() override;
    void analyzeFile (const juce::File&);
    void showFileResult (const kb::Result&, const juce::String& name);
    juce::String summaryText() const;

    KeyBpmProcessor& proc;
    juce::TextButton resetButton { "Reset" }, copyButton { "Copy result" };
    std::unique_ptr<FileJob> job;
    kb::Result shown;
    bool showingFile = false, dragOver = false, analyzingFile = false;
    juce::String fileName;
    double fileProgress = 0.0;
    juce::String status;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyBpmEditor)
};
