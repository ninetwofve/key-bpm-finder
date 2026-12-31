// Renders the plugin window offscreen to a PNG so the layout can be inspected without a DAW.
#include "../Source/KeyBpmProcessor.h"
#include <cmath>
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::String dir = argc > 1 ? argv[1] : "/tmp";

    // 40 s of a G - Em - C - D loop at 120 BPM with a kick on every beat
    const double fs = 44100.0, beat = 0.5;
    std::vector<float> sig ((size_t) (40 * fs), 0.f);
    auto note = [&] (double t0, double dur, double midi, double amp)
    {
        double f0 = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
        for (size_t i = 0; i < (size_t) (dur * fs) && (size_t) (t0 * fs) + i < sig.size(); ++i)
        {
            double t = (double) i / fs, env = std::min (1.0, t / 0.01) * std::exp (-t * 0.8), v = 0;
            for (int h = 1; h <= 6; ++h) v += std::sin (2 * kb::kPi * f0 * h * t) / h;
            sig[(size_t) (t0 * fs) + i] += (float) (amp * env * v);
        }
    };
    int roots[4] = { 7, 4, 0, 2 }; bool mins[4] = { false, true, false, false };
    for (int pass = 0; pass < 5; ++pass)
        for (int c = 0; c < 4; ++c)
        {
            double t = (pass * 4 + c) * 4 * beat; int r = roots[c];
            note (t, 4 * beat, 60 + r, 0.18); note (t, 4 * beat, 60 + r + (mins[c] ? 3 : 4), 0.18);
            note (t, 4 * beat, 60 + r + 7, 0.18); note (t, 4 * beat, 36 + r, 0.3);
        }
    for (double t = 0; t < 40.0; t += beat)
    {
        double ph = 0;
        for (size_t i = 0; i < (size_t) (0.2 * fs) && (size_t) (t * fs) + i < sig.size(); ++i)
        { double tt = (double) i / fs; ph += 2 * kb::kPi * (45 + 90 * std::exp (-tt * 30)) / fs; sig[(size_t) (t * fs) + i] += (float) (0.7 * std::sin (ph) * std::exp (-tt * 12)); }
    }

    KeyBpmProcessor p; p.prepareToPlay (fs, 512); juce::MidiBuffer midi;
    for (int pos = 0, blk = 0; pos + 512 <= (int) sig.size(); pos += 512, ++blk)
    {
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i) { b.setSample (0, i, sig[(size_t) (pos + i)]); b.setSample (1, i, sig[(size_t) (pos + i)]); }
        p.processBlock (b, midi);
        if (blk % 4 == 3) juce::Thread::sleep (3);
    }
    for (int i = 0; i < 60; ++i) { juce::Thread::sleep (100); if (p.latest().seconds > 39) break; }

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (800);     // let the editor's timer pull the result
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (dir + "/key_bpm.png"); f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, out);
    return 0;
}
