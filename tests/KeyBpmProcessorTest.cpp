// Headless test of the real KeyBpmProcessor: audio thread -> FIFO -> analysis thread -> result.
#include "../Source/KeyBpmProcessor.h"
#include <cmath>
#include <cstdio>

static int fails = 0;
#define CHECK(c, msg) do { bool ok_ = (c); std::printf("%s %s\n", ok_ ? "PASS" : "FAIL", msg); if (! ok_) ++fails; } while (0)

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double fs = 44100.0, bpm = 120.0, beat = 60.0 / bpm;
    const int total = (int) (40.0 * fs);
    std::vector<float> sig ((size_t) total, 0.f);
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
    // G major: G, Em, C, D (2 s each), plus bass and a kick every beat
    int roots[4] = { 7, 4, 0, 2 }; bool mins[4] = { false, true, false, false };
    for (int pass = 0; pass < 6; ++pass)
        for (int c = 0; c < 4; ++c)
        {
            double t = (pass * 4 + c) * 4 * beat; int r = roots[c]; double m0 = 60 + r;
            note (t, 4 * beat, m0, 0.18); note (t, 4 * beat, m0 + (mins[c] ? 3 : 4), 0.18); note (t, 4 * beat, m0 + 7, 0.18); note (t, 4 * beat, 36 + r, 0.3);
        }
    for (double t = 0; t < 40.0; t += beat)
    {
        double ph = 0;
        for (size_t i = 0; i < (size_t) (0.2 * fs) && (size_t) (t * fs) + i < sig.size(); ++i)
        { double tt = (double) i / fs; ph += 2 * kb::kPi * (45 + 90 * std::exp (-tt * 30)) / fs; sig[(size_t) (t * fs) + i] += (float) (0.7 * std::sin (ph) * std::exp (-tt * 12)); }
    }

    KeyBpmProcessor p;
    p.prepareToPlay (fs, 512);
    juce::MidiBuffer midi;
    bool passthrough = true;
    for (int pos = 0, blk = 0; pos + 512 <= total; pos += 512, ++blk)
    {
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i) { b.setSample (0, i, sig[(size_t) (pos + i)]); b.setSample (1, i, sig[(size_t) (pos + i)]); }
        auto ref = b;
        p.processBlock (b, midi);
        for (int i = 0; i < 512; ++i) if (b.getSample (0, i) != ref.getSample (0, i)) passthrough = false;
        if (blk % 4 == 3) juce::Thread::sleep (3);          // roughly 15x real time, so the analysis thread keeps up
    }
    CHECK (passthrough, "audio passes through unchanged");
    CHECK (! p.fifoOverflowed(), "analysis kept up (no dropped audio)");

    kb::Result r;
    for (int i = 0; i < 100; ++i) { juce::Thread::sleep (100); r = p.latest(); if (r.seconds > 39.0) break; }
    std::printf ("   result: %s, %.1f BPM (half %.1f, double %.1f), analysed %.1f s\n", r.keyName().c_str(), r.bpm, r.bpmHalf, r.bpmDouble, r.seconds);
    CHECK (r.seconds > 38.0, "analysis thread consumed all the audio");
    CHECK (r.keyValid && r.tonic == 7 && ! r.minor, "key detected through the plugin: G major");
    CHECK (r.bpmValid && std::fabs (r.bpm - 120.0) < 1.5, "tempo detected through the plugin: 120 BPM");

    p.requestReset();
    juce::Thread::sleep (400);
    CHECK (p.latest().seconds == 0.0, "Reset clears the result");
    std::printf (fails ? "FAILURES: %d\n" : "ALL PASSED\n", fails);
    return fails;
}
