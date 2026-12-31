#include "KeyBpmProcessor.h"
#include "KeyBpmEditor.h"

// Background thread: drains the audio FIFO into the analyzer and publishes a fresh result about once a second.
class KeyBpmProcessor::Worker : public juce::Thread
{
public:
    explicit Worker (KeyBpmProcessor& o) : juce::Thread ("KeyBpm analysis"), owner (o) {}

    void run() override
    {
        auto analyzer = std::make_unique<kb::Analyzer> (owner.sampleRateHz.load());
        double rate = owner.sampleRateHz.load();
        std::vector<float> tmp (8192);
        bool dirty = false;
        juce::uint32 lastPublish = 0;

        while (! threadShouldExit())
        {
            if (owner.resetRequested.exchange (false) || std::abs (rate - owner.sampleRateHz.load()) > 0.5)
            {
                rate = owner.sampleRateHz.load();
                analyzer = std::make_unique<kb::Analyzer> (rate);
                owner.fifo.reset();
                { std::lock_guard<std::mutex> l (owner.resultLock); owner.latestResult = {}; }
                owner.overflow = false;
                dirty = false;
            }

            int ready;
            while ((ready = owner.fifo.getNumReady()) > 0)
            {
                const int n = juce::jmin (ready, (int) tmp.size());
                int s1, n1, s2, n2;
                owner.fifo.prepareToRead (n, s1, n1, s2, n2);
                if (n1 > 0) std::copy (owner.ring.begin() + s1, owner.ring.begin() + s1 + n1, tmp.begin());
                if (n2 > 0) std::copy (owner.ring.begin() + s2, owner.ring.begin() + s2 + n2, tmp.begin() + n1);
                owner.fifo.finishedRead (n1 + n2);
                analyzer->push (tmp.data(), n1 + n2);
                dirty = true;
            }

            const auto now = juce::Time::getMillisecondCounter();
            if (dirty && now - lastPublish > 1000)
            {
                auto r = analyzer->result();
                { std::lock_guard<std::mutex> l (owner.resultLock); owner.latestResult = r; }
                dirty = false;
                lastPublish = now;
            }
            wait (100);
        }
    }

private:
    KeyBpmProcessor& owner;
};

KeyBpmProcessor::KeyBpmProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    scratch.resize (8192);
    worker = std::make_unique<Worker> (*this);
    worker->startThread();
}

KeyBpmProcessor::~KeyBpmProcessor()
{
    worker->stopThread (3000);
}

void KeyBpmProcessor::prepareToPlay (double sr, int maxBlock)
{
    scratch.resize ((size_t) juce::jmax (maxBlock, 8192));
    sampleRateHz = sr;
}

bool KeyBpmProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void KeyBpmProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;       // audio passes through untouched; we only listen
    bool isPlaying = true;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm()) hostBpm = *b;
        }
    playing = isPlaying;
    if (! isPlaying) return;

    const int total = buffer.getNumSamples();
    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : l;
    for (int off = 0; off < total; off += (int) scratch.size())
    {
        const int n = juce::jmin ((int) scratch.size(), total - off);
        for (int i = 0; i < n; ++i) scratch[(size_t) i] = 0.5f * (l[off + i] + r[off + i]);
        if (fifo.getFreeSpace() < n) { overflow = true; return; }      // analysis fell behind: drop rather than block audio
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) std::copy (scratch.begin(), scratch.begin() + n1, ring.begin() + s1);
        if (n2 > 0) std::copy (scratch.begin() + n1, scratch.begin() + n1 + n2, ring.begin() + s2);
        fifo.finishedWrite (n1 + n2);
    }
}

juce::AudioProcessorEditor* KeyBpmProcessor::createEditor() { return new KeyBpmEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeyBpmProcessor(); }
