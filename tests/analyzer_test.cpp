// Synthetic tests for kb::Analyzer. Synthetic audio is EASIER than real music, so treat results as a sanity check,
// not as an accuracy guarantee.
#include "../Source/Analyzer.h"
#include <cstdio>
#include <cstdlib>
#include <random>

static const double FS = 44100.0;
static std::mt19937 rng (12345);

static void addNote (std::vector<float>& out, double t0, double dur, double midi, double amp, int harmonics = 6)
{
    const double f0 = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
    const size_t s0 = (size_t) (t0 * FS), n = (size_t) (dur * FS);
    for (size_t i = 0; i < n && s0 + i < out.size(); ++i)
    {
        const double t = (double) i / FS;
        const double env = std::min (1.0, t / 0.01) * std::exp (-t * 0.8) * std::min (1.0, (dur - t) / 0.03);
        double v = 0;
        for (int h = 1; h <= harmonics; ++h) if (f0 * h < FS / 2.2) v += std::sin (2 * kb::kPi * f0 * h * t) / h;
        out[s0 + i] += (float) (amp * env * v);
    }
}
static void addKick (std::vector<float>& o, double t0, double amp = 0.9)
{
    size_t s0 = (size_t) (t0 * FS), n = (size_t) (0.25 * FS); double ph = 0;
    for (size_t i = 0; i < n && s0 + i < o.size(); ++i) { double t = (double) i / FS; double f = 45 + 90 * std::exp (-t * 30); ph += 2 * kb::kPi * f / FS; o[s0 + i] += (float) (amp * std::sin (ph) * std::exp (-t * 12)); }
}
static void addNoise (std::vector<float>& o, double t0, double dur, double amp, double decay, bool highpass)
{
    std::normal_distribution<double> nd (0, 1); size_t s0 = (size_t) (t0 * FS), n = (size_t) (dur * FS); double prev = 0;
    for (size_t i = 0; i < n && s0 + i < o.size(); ++i) { double x = nd (rng); double y = highpass ? x - prev : x; prev = x; o[s0 + i] += (float) (amp * y * std::exp (-(double) i / FS * decay)); }
}

// ------------- key test
static std::vector<float> keySong (int tonic, bool minor, bool withDrums)
{
    const double bpm = 100, beat = 60.0 / bpm; const double len = 16 * 2 * beat * 2;      // two passes of 16 chords
    std::vector<float> o ((size_t) (len * FS) + 1000, 0.f);
    // chords as scale-degree semitone offsets of the root
    struct C { int root; bool min; };
    std::vector<C> prog;
    if (! minor) prog = { {0,false},{9,true},{5,false},{7,false},  {0,false},{5,false},{7,false},{0,false} };       // I vi IV V | I IV V I
    else         prog = { {0,true},{5,true},{7,true},{0,true},    {0,true},{8,false},{10,false},{0,true} };          // i iv v i | i VI VII i
    double t = 0;
    for (int pass = 0; pass < 4; ++pass)
        for (auto& c : prog)
        {
            const int root = tonic + c.root;
            const double m0 = 60 + (root % 12);
            addNote (o, t, 2 * beat, m0, 0.18); addNote (o, t, 2 * beat, m0 + (c.min ? 3 : 4), 0.18); addNote (o, t, 2 * beat, m0 + 7, 0.18);
            addNote (o, t, 2 * beat, 36 + (root % 12), 0.30, 4);                                   // bass
            t += 2 * beat;
        }
    if (withDrums)
        for (double b = 0; b < t; b += beat) { addKick (o, b, 0.6); addNoise (o, b + beat / 2, 0.04, 0.15, 90, true); if (std::fmod (b / beat, 2.0) == 1.0) addNoise (o, b, 0.12, 0.25, 30, false); }
    return o;
}

static int semis (int a, bool am, int b, bool bm) { (void) am; (void) bm; return ((a - b) % 12 + 12) % 12; }

static void runKeyTests (bool drums, int& exact, int& related, int total)
{
    for (int m = 0; m < 2; ++m)
        for (int t = 0; t < 12; ++t)
        {
            auto sig = keySong (t, m == 1, drums);
            kb::Analyzer a (FS);
            for (size_t i = 0; i < sig.size(); i += 441) a.push (sig.data() + i, (int) std::min<size_t> (441, sig.size() - i));
            auto r = a.result();
            bool ok = r.keyValid && r.tonic == t && r.minor == (m == 1);
            bool rel = r.keyValid && ((r.minor != (m == 1) && ((m == 1 && r.tonic == (t + 3) % 12) || (m == 0 && r.tonic == (t + 9) % 12))) ||   // relative major/minor
                                      (r.minor == (m == 1) && (semis (r.tonic, r.minor, t, m == 1) == 7 || semis (r.tonic, r.minor, t, m == 1) == 5)));   // fifth neighbour
            if (ok) ++exact; else if (rel) ++related;
            if (! ok) std::printf ("   miss: true %s %s  ->  %s (alt %s, conf %.2f)\n", kb::noteName (t, m == 1), m ? "minor" : "major", r.keyName().c_str(), r.altKeyName().c_str(), r.keyConfidence);
        }
    (void) total;
}

// ------------- tempo test
static std::vector<float> drumLoop (double bpm, int style, double seconds = 40)
{
    std::vector<float> o ((size_t) (seconds * FS), 0.f); const double beat = 60.0 / bpm;
    // a quiet chord pad underneath so it isn't pure drums
    for (double t = 0; t < seconds; t += 4 * beat) { addNote (o, t, 4 * beat, 57, 0.08); addNote (o, t, 4 * beat, 60, 0.08); addNote (o, t, 4 * beat, 64, 0.08); }
    for (int bar = 0; bar * 4 * beat < seconds; ++bar)
    {
        const double b0 = bar * 4 * beat;
        if (style == 0)        // house/pop: four on the floor, snare on 2 and 4, off-beat hats
        {
            for (int k = 0; k < 4; ++k) { addKick (o, b0 + k * beat); if (k % 2 == 1) addNoise (o, b0 + k * beat, 0.12, 0.35, 30, false); addNoise (o, b0 + k * beat + beat / 2, 0.04, 0.2, 90, true); }
        }
        else if (style == 1)   // trap (half-time): kicks syncopated, ONE snare on beat 3, 16th hats
        {
            for (double kpos : { 0.0, 1.75, 2.5, 3.25 }) addKick (o, b0 + kpos * beat);
            addNoise (o, b0 + 2 * beat, 0.14, 0.4, 28, false);
            for (int h = 0; h < 16; ++h) addNoise (o, b0 + h * beat / 4, 0.03, h % 2 ? 0.08 : 0.16, 120, true);
        }
        else                    // boom bap: kick 1 and 2.5, snare 2 and 4, swung-ish 8th hats
        {
            for (double kpos : { 0.0, 2.5 }) addKick (o, b0 + kpos * beat);
            for (int k = 1; k < 4; k += 2) addNoise (o, b0 + k * beat, 0.15, 0.4, 25, false);
            for (int h = 0; h < 8; ++h) addNoise (o, b0 + h * beat / 2, 0.03, 0.12, 100, true);
        }
    }
    return o;
}

int main()
{
    int fails = 0;
    for (int drums = 0; drums < 2; ++drums)
    {
        int exact = 0, related = 0;
        std::printf ("KEY test (%s): 24 synthetic songs\n", drums ? "with drums" : "clean");
        runKeyTests (drums == 1, exact, related, 24);
        std::printf ("  exact %d/24, relative/fifth-neighbour miss %d, other %d\n", exact, related, 24 - exact - related);
        if (exact < (drums ? 20 : 22)) { std::printf ("  FAIL\n"); ++fails; } else std::printf ("  PASS\n");
    }

    std::printf ("TEMPO test:\n");
    int good = 0, tot = 0, primaryOk = 0;
    struct T { double bpm; int style; const char* name; };
    std::vector<T> ts;
    for (double b : { 90.0, 100.0, 110.0, 120.0, 124.0, 128.0, 135.0, 150.0, 160.0, 174.0 }) ts.push_back ({ b, 0, "house/pop" });
    for (double b : { 130.0, 140.0, 145.0, 150.0, 160.0 })                                 ts.push_back ({ b, 1, "trap" });
    for (double b : { 80.0, 85.0, 90.0, 95.0 })                                            ts.push_back ({ b, 2, "boom bap" });
    for (auto& t : ts)
    {
        auto sig = drumLoop (t.bpm, t.style);
        kb::Analyzer a (FS);
        for (size_t i = 0; i < sig.size(); i += 441) a.push (sig.data() + i, (int) std::min<size_t> (441, sig.size() - i));
        auto r = a.result();
        auto near = [&] (double x) { return x > 0 && std::fabs (x - t.bpm) <= std::max (1.0, 0.012 * t.bpm); };
        const bool prim = r.bpmValid && near (r.bpm), any = prim || near (r.bpmHalf) || near (r.bpmDouble);
        ++tot; if (any) ++good; if (prim) ++primaryOk;
        std::printf ("  %-9s true %6.1f -> %6.1f (half %5.1f, dbl %5.1f, conf %.2f) %s\n", t.name, t.bpm, r.bpm, r.bpmHalf, r.bpmDouble, r.bpmConfidence, prim ? "ok" : any ? "ALT-ONLY" : "MISS");
    }
    std::printf ("  primary correct %d/%d, correct incl. half/double %d/%d\n", primaryOk, tot, good, tot);
    if (primaryOk < tot * 0.75 || good < tot * 0.95) { std::printf ("  FAIL\n"); ++fails; } else std::printf ("  PASS\n");

    // streaming consistency: odd block sizes give the same answer
    {
        auto sig = drumLoop (128, 0, 30); kb::Analyzer a (FS), b (FS);
        a.push (sig.data(), (int) sig.size());
        size_t i = 0, bs[] = { 1, 7, 512, 1000, 33, 4096 }; int k = 0;
        while (i < sig.size()) { size_t n = std::min (bs[k++ % 6], sig.size() - i); b.push (sig.data() + i, (int) n); i += n; }
        auto ra = a.result(), rb = b.result();
        bool same = ra.tonic == rb.tonic && std::fabs (ra.bpm - rb.bpm) < 0.2;
        std::printf ("streaming vs one-shot: %s\n", same ? "PASS" : "FAIL"); if (! same) ++fails;
    }
    std::printf (fails ? "FAILURES: %d\n" : "ALL PASSED\n", fails);
    return fails;
}
