#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <mutex>
#include "Analyzer.h"

class KeyBpmProcessor : public juce::AudioProcessor
{
public:
    KeyBpmProcessor();
    ~KeyBpmProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Key BPM Finder"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // for the editor / tests (any thread)
    kb::Result latest() const { std::lock_guard<std::mutex> l (resultLock); return latestResult; }
    void requestReset() { resetRequested = true; }
    double hostTempo() const { return hostBpm.load(); }     // 0 if the host doesn't say
    bool hostIsPlaying() const { return playing.load(); }
    bool fifoOverflowed() const { return overflow.load(); }

private:
    class Worker;
    std::unique_ptr<Worker> worker;

    juce::AbstractFifo fifo { 1 << 19 };
    std::vector<float> ring = std::vector<float> (1 << 19);
    std::vector<float> scratch;
    std::atomic<double> sampleRateHz { 44100.0 };
    std::atomic<bool> resetRequested { false }, playing { false }, overflow { false };
    std::atomic<double> hostBpm { 0.0 };
    mutable std::mutex resultLock;
    kb::Result latestResult;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyBpmProcessor)
};
