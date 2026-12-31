#include "KeyBpmEditor.h"

namespace
{
    const juce::Colour bg (0xff0e1014), panel (0xff171a21), line (0xff262b36), text (0xffe6e9ef),
                       dim (0xff8a93a3), accent (0xff3dd6c6), warn (0xffffb454);

    juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

    juce::String bpmText (double v)
    {
        if (std::fabs (v - std::round (v)) < 0.05) return juce::String ((int) std::lround (v));
        return juce::String (std::round (v * 10.0) / 10.0, 1);
    }
}

// Reads a whole audio file on a background thread and runs the analyzer over it (like uploading to a website).
class KeyBpmEditor::FileJob : public juce::Thread
{
public:
    FileJob (KeyBpmEditor& e, juce::File f) : juce::Thread ("KeyBpm file"), editor (e), file (std::move (f)) {}
    ~FileJob() override { stopThread (4000); }

    void run() override
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        juce::Component::SafePointer<KeyBpmEditor> safe (&editor);
        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            juce::MessageManager::callAsync ([safe] { if (safe) { safe->analyzingFile = false; safe->status = "Could not read that file."; safe->repaint(); } });
            return;
        }
        kb::Analyzer analyzer (reader->sampleRate);
        const juce::int64 maxSamples = (juce::int64) (reader->sampleRate * 600.0);     // first 10 minutes is plenty
        const juce::int64 total = juce::jmin (reader->lengthInSamples, maxSamples);
        juce::AudioBuffer<float> buf (2, 65536);
        std::vector<float> mono (65536);
        for (juce::int64 pos = 0; pos < total && ! threadShouldExit(); pos += 65536)
        {
            const int n = (int) juce::jmin ((juce::int64) 65536, total - pos);
            buf.clear();
            reader->read (&buf, 0, n, pos, true, true);
            const float* l = buf.getReadPointer (0);
            const float* r = reader->numChannels > 1 ? buf.getReadPointer (1) : l;
            for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (l[i] + r[i]);
            analyzer.push (mono.data(), n);
            const double p = (double) (pos + n) / (double) total;
            juce::MessageManager::callAsync ([safe, p] { if (safe) { safe->fileProgress = p; safe->repaint(); } });
        }
        if (threadShouldExit()) return;
        auto res = analyzer.result();
        auto name = file.getFileName();
        juce::MessageManager::callAsync ([safe, res, name] { if (safe) safe->showFileResult (res, name); });
    }

private:
    KeyBpmEditor& editor;
    juce::File file;
};

KeyBpmEditor::KeyBpmEditor (KeyBpmProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setSize (440, 440);
    for (auto* b : { &resetButton, &copyButton })
    {
        b->setColour (juce::TextButton::buttonColourId, panel);
        b->setColour (juce::TextButton::textColourOffId, text);
        addAndMakeVisible (*b);
    }
    resetButton.onClick = [this] { job.reset(); analyzingFile = false; showingFile = false; shown = {}; status.clear(); proc.requestReset(); repaint(); };
    copyButton.onClick = [this]
    {
        auto t = summaryText();
        if (t.isNotEmpty()) { juce::SystemClipboard::copyTextToClipboard (t); status = "Copied: " + t; }
        else status = "Nothing to copy yet.";
        repaint();
    };
    startTimerHz (4);
}

KeyBpmEditor::~KeyBpmEditor() { stopTimer(); job.reset(); }

bool KeyBpmEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".mp3" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".m4a" || ext == ".ogg") return true;
    }
    return false;
}

void KeyBpmEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files) if (isInterestedInFileDrag ({ f })) { analyzeFile (juce::File (f)); return; }
    repaint();
}

void KeyBpmEditor::analyzeFile (const juce::File& f)
{
    job.reset();
    analyzingFile = true; showingFile = false; fileProgress = 0; fileName = f.getFileName(); status = "Analyzing " + fileName + "...";
    job = std::make_unique<FileJob> (*this, f);
    job->startThread();
    repaint();
}

void KeyBpmEditor::showFileResult (const kb::Result& r, const juce::String& name)
{
    analyzingFile = false; showingFile = true; shown = r; fileName = name;
    status = "Analyzed file: " + name;
    repaint();
}

void KeyBpmEditor::timerCallback()
{
    if (! showingFile && ! analyzingFile)
    {
        shown = proc.latest();
        if (proc.fifoOverflowed()) status = "Analysis fell behind; press Reset.";
        else if (shown.seconds <= 0) status = proc.hostIsPlaying() ? "Listening..." : "Press play in FL Studio, or drop an audio file here.";
        else status = (proc.hostIsPlaying() ? "Listening: " : "Paused: ") + juce::String ((int) shown.seconds) + " s analysed";
    }
    repaint();
}

juce::String KeyBpmEditor::summaryText() const
{
    if (! shown.keyValid && ! shown.bpmValid) return {};
    juce::String t;
    if (shown.keyValid) t << u8 (shown.keyName()) << " (" << shown.camelotCode() << ")";
    if (shown.keyValid && shown.bpmValid) t << ", ";
    if (shown.bpmValid) t << bpmText (shown.bpm) << " BPM";
    return t;
}

void KeyBpmEditor::resized()
{
    auto r = getLocalBounds().reduced (20);
    auto row = r.removeFromBottom (30);
    resetButton.setBounds (row.removeFromLeft (110));
    row.removeFromLeft (8);
    copyButton.setBounds (row.removeFromLeft (130));
}

void KeyBpmEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (juce::FontOptions (16.0f).withStyle ("Bold"));
    g.drawText ("KEY  +  BPM", 20, 14, 300, 24, juce::Justification::centredLeft);

    auto card = juce::Rectangle<float> (20.f, 50.f, (float) getWidth() - 40.f, 172.f);
    g.setColour (panel); g.fillRoundedRectangle (card, 8.f);
    g.setColour (dragOver ? accent : line); g.drawRoundedRectangle (card, 8.f, dragOver ? 2.f : 1.f);

    g.setColour (dim); g.setFont (11.f);
    g.drawText ("KEY", card.toNearestInt().withTrimmedLeft (16).withHeight (26).translated (0, 6), juce::Justification::centredLeft);
    g.setColour (shown.keyValid ? text : dim);
    g.setFont (juce::FontOptions (shown.keyValid ? 38.0f : 22.0f).withStyle ("Bold"));
    g.drawText (shown.keyValid ? u8 (shown.keyName()) : juce::String ("-"), card.toNearestInt().withTrimmedLeft (16).withTrimmedTop (30).withHeight (50), juce::Justification::centredLeft);

    g.setFont (13.f); g.setColour (dim);
    if (shown.keyValid)
    {
        const bool sure = shown.keyConfidence > 0.33;
        juce::String l1 = "Camelot " + juce::String (shown.camelotCode()) + "    "
                        + (shown.keyConfidence > 0.66 ? "confidence: high" : sure ? "confidence: medium" : "confidence: low");
        g.setColour (sure ? dim : warn);
        g.drawText (l1, card.toNearestInt().withTrimmedLeft (16).withTrimmedTop (84).withHeight (20), juce::Justification::centredLeft);
        if (shown.keyConfidence <= 0.66)
        {
            g.setColour (dim);
            g.drawText ("could also be " + u8 (shown.altKeyName()), card.toNearestInt().withTrimmedLeft (16).withTrimmedTop (104).withHeight (20), juce::Justification::centredLeft);
        }
    }

    auto right = card.toNearestInt().withTrimmedLeft (card.getWidth() > 0 ? (int) (card.getWidth() * 0.58f) : 0);
    g.setColour (dim); g.setFont (11.f);
    g.drawText ("BPM", right.withHeight (26).translated (0, 6), juce::Justification::centredLeft);
    g.setColour (shown.bpmValid ? text : dim);
    g.setFont (juce::FontOptions (shown.bpmValid ? 38.0f : 22.0f).withStyle ("Bold"));
    g.drawText (shown.bpmValid ? bpmText (shown.bpm) : juce::String ("-"), right.withTrimmedTop (30).withHeight (50), juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (13.f);
    if (shown.bpmValid)
    {
        juce::String alt;
        if (shown.bpmHalf > 0) alt << bpmText (shown.bpmHalf) << " (half)  ";
        if (shown.bpmDouble > 0 && shown.bpmDouble <= 220) alt << bpmText (shown.bpmDouble) << " (double)";
        g.drawText (alt, right.withTrimmedTop (84).withHeight (22), juce::Justification::centredLeft);
    }
    else if (shown.seconds > 0)
        g.drawText ("needs ~15 s of audio", right.withTrimmedTop (84).withHeight (22), juce::Justification::centredLeft);

    auto host = proc.hostTempo();
    g.setColour (dim);
    g.drawText (host > 0 ? "FL project tempo: " + bpmText (host) + " BPM  (the project's tempo, not the audio's)" : "FL project tempo: not reported by the host",
                card.toNearestInt().withTrimmedLeft (16).withTrimmedTop (140).withHeight (24), juce::Justification::centredLeft);

    g.setColour (dragOver ? accent : dim);
    auto drop = juce::Rectangle<int> (20, 234, getWidth() - 40, 62);
    g.drawRoundedRectangle (drop.toFloat(), 8.f, 1.f);
    g.setFont (13.f);
    g.drawText (analyzingFile ? "Analyzing " + fileName + "  " + juce::String ((int) (fileProgress * 100)) + "%"
                              : "Drop an audio file here to analyze it (wav, mp3, aiff, flac, m4a)",
                drop, juce::Justification::centred);

    g.setColour (dim); g.setFont (12.f);
    g.drawFittedText (status, 20, 304, getWidth() - 40, 30, juce::Justification::topLeft, 2);
    g.drawFittedText ("Live mode listens to everything that reaches this plugin on the Master. To read one sample, solo it and press play. "
                      "Key detection can confuse a major key with its relative minor.",
                      20, 340, getWidth() - 40, 44, juce::Justification::topLeft, 3);
}
