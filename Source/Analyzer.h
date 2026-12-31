// Key + tempo estimation. Pure C++17, no dependencies, so it can be unit-tested away from any DAW.
//   Key:   chromagram (spectral peaks folded to 12 pitch classes) correlated with Krumhansl-Kessler key profiles.
//   Tempo: log-spectral-flux onset envelope, autocorrelation, harmonic comb scoring with a mild tempo prior.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

namespace kb
{
constexpr double kPi = 3.14159265358979323846;

class FFT
{
public:
    FFT() = default;
    explicit FFT (int n) { init (n); }
    void init (int n)
    {
        N = n;
        int lg = 0; while ((1 << lg) < n) ++lg;
        rev.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i) rev[(size_t) i] = (rev[(size_t) (i >> 1)] >> 1) | ((i & 1) << (lg - 1));
        tw.resize ((size_t) n / 2);
        for (int k = 0; k < n / 2; ++k) tw[(size_t) k] = std::polar (1.0f, (float) (-2.0 * kPi * k / n));
    }
    void forward (std::vector<std::complex<float>>& a) const
    {
        for (int i = 0; i < N; ++i) { int j = rev[(size_t) i]; if (j > i) std::swap (a[(size_t) i], a[(size_t) j]); }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len >> 1, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; ++k)
                {
                    auto t = a[(size_t) (i + k + half)] * tw[(size_t) (k * step)];
                    auto u = a[(size_t) (i + k)];
                    a[(size_t) (i + k)] = u + t;
                    a[(size_t) (i + k + half)] = u - t;
                }
        }
    }
    int size() const { return N; }
private:
    int N = 0;
    std::vector<int> rev;
    std::vector<std::complex<float>> tw;
};

// Sliding Hann-windowed STFT fed with arbitrary block sizes.
class Stft
{
public:
    Stft (int n, int h) : N (n), hop (h), fft (n), work ((size_t) n), win ((size_t) n)
    {
        for (int i = 0; i < n; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
    }
    template <class F> void push (const float* x, int n, F&& cb)
    {
        buf.insert (buf.end(), x, x + n);
        size_t pos = 0;
        while (buf.size() - pos >= (size_t) N)
        {
            float peak = 0.f;
            for (int i = 0; i < N; ++i) { float v = buf[pos + (size_t) i]; peak = std::max (peak, std::fabs (v)); work[(size_t) i] = { v * win[(size_t) i], 0.f }; }
            fft.forward (work);
            cb (work, peak);
            pos += (size_t) hop;
        }
        buf.erase (buf.begin(), buf.begin() + (std::ptrdiff_t) pos);
    }
    void reset() { buf.clear(); }
    int size() const { return N; }
private:
    int N, hop;
    FFT fft;
    std::vector<std::complex<float>> work;
    std::vector<float> win, buf;
};

inline const char* noteName (int pc, bool minor)
{
    static const char* maj[12] = { "C", "D\xE2\x99\xAD", "D", "E\xE2\x99\xAD", "E", "F", "F\xE2\x99\xAF", "G", "A\xE2\x99\xAD", "A", "B\xE2\x99\xAD", "B" };
    static const char* min[12] = { "C", "C\xE2\x99\xAF", "D", "E\xE2\x99\xAD", "E", "F", "F\xE2\x99\xAF", "G", "G\xE2\x99\xAF", "A", "B\xE2\x99\xAD", "B" };
    return (minor ? min : maj)[((pc % 12) + 12) % 12];
}
inline std::string camelot (int pc, bool minor)
{
    static const int maj[12] = { 8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1 };
    static const int min[12] = { 5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10 };
    pc = ((pc % 12) + 12) % 12;
    return std::to_string (minor ? min[pc] : maj[pc]) + (minor ? "A" : "B");
}

struct Result
{
    bool keyValid = false, bpmValid = false;
    int tonic = 0;                 // 0 = C
    bool minor = false;
    double keyConfidence = 0;      // 0..1 (margin between best and runner-up)
    int altTonic = 0; bool altMinor = false;   // runner-up key
    double bpm = 0;                // best estimate
    double bpmHalf = 0, bpmDouble = 0;         // other plausible readings
    double bpmConfidence = 0;      // 0..1
    double seconds = 0;
    std::string keyName() const { return std::string (noteName (tonic, minor)) + (minor ? " minor" : " major"); }
    std::string altKeyName() const { return std::string (noteName (altTonic, altMinor)) + (altMinor ? " minor" : " major"); }
    std::string camelotCode() const { return camelot (tonic, minor); }
};

class Analyzer
{
public:
    explicit Analyzer (double sampleRate) : fs (sampleRate), chromaStft (16384, 8192), onsetStft (1024, 256)
    {
        onsetRate = fs / 256.0;
        prevS.assign (513, 0.f);
        reset();
    }

    void reset()
    {
        chroma.fill (0.0);
        chromaFrames = 0;
        env.clear();
        std::fill (prevS.begin(), prevS.end(), 0.f);
        samples = 0;
        chromaStft.reset(); onsetStft.reset();
        first = true;
    }

    void push (const float* mono, int n)
    {
        samples += (uint64_t) n;
        chromaStft.push (mono, n, [this] (const std::vector<std::complex<float>>& s, float peak) { onChromaFrame (s, peak); });
        onsetStft.push (mono, n, [this] (const std::vector<std::complex<float>>& s, float) { onOnsetFrame (s); });
    }

    Result result() const
    {
        Result r;
        r.seconds = (double) samples / fs;
        estimateKey (r);
        estimateTempo (r);
        return r;
    }

private:
    // ------------------------------------------------------------ key
    void onChromaFrame (const std::vector<std::complex<float>>& s, float peak)
    {
        if (peak < 1e-3f) return;                                  // silence
        const int N = chromaStft.size();
        const int kmin = std::max (2, (int) std::ceil (110.0 * N / fs));
        const int kmax = std::min (N / 2 - 2, (int) (4000.0 * N / fs));
        if (kmax <= kmin) return;
        magBuf.resize ((size_t) N / 2 + 1);
        float mx = 0.f;
        for (int k = kmin - 1; k <= kmax + 1; ++k) { magBuf[(size_t) k] = std::abs (s[(size_t) k]); if (k >= kmin && k <= kmax) mx = std::max (mx, magBuf[(size_t) k]); }
        if (mx <= 0.f) return;
        std::array<double, 12> c {}; double total = 0;
        for (int k = kmin; k <= kmax; ++k)
        {
            const float a = magBuf[(size_t) k - 1], b = magBuf[(size_t) k], d = magBuf[(size_t) k + 1];
            if (! (b > a && b >= d) || b < 0.03f * mx) continue;       // spectral peaks only
            const double la = std::log (a + 1e-9), lb = std::log (b + 1e-9), ld = std::log (d + 1e-9);
            double denom = la - 2 * lb + ld;
            double delta = std::fabs (denom) > 1e-12 ? 0.5 * (la - ld) / denom : 0.0;
            delta = std::max (-0.5, std::min (0.5, delta));
            const double f = (k + delta) * fs / N;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
            const double w = std::sqrt ((double) b / mx) / (1.0 + (f / 2000.0) * (f / 2000.0));
            c[(size_t) pc] += w; total += w;
        }
        if (total <= 0) return;
        for (int i = 0; i < 12; ++i) chroma[(size_t) i] += c[(size_t) i] / total;
        ++chromaFrames;
    }

    static double pearson (const std::array<double, 12>& x, const double* y)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += x[(size_t) i]; my += y[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) { double a = x[(size_t) i] - mx, b = y[i] - my; sxy += a * b; sxx += a * a; syy += b * b; }
        return (sxx > 0 && syy > 0) ? sxy / std::sqrt (sxx * syy) : 0.0;
    }

    void estimateKey (Result& r) const
    {
        if (chromaFrames < 4) return;
        static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        struct S { double v; int t; bool m; };
        std::vector<S> sc;
        for (int t = 0; t < 12; ++t)
            for (int m = 0; m < 2; ++m)
            {
                double rot[12];
                for (int i = 0; i < 12; ++i) rot[(i + t) % 12] = (m ? minor : major)[i];
                sc.push_back ({ pearson (chroma, rot), t, m == 1 });
            }
        std::sort (sc.begin(), sc.end(), [] (const S& a, const S& b) { return a.v > b.v; });
        r.keyValid = true;
        r.tonic = sc[0].t; r.minor = sc[0].m;
        r.altTonic = sc[1].t; r.altMinor = sc[1].m;
        r.keyConfidence = std::max (0.0, std::min (1.0, (sc[0].v - sc[1].v) / 0.12));
    }

    // ------------------------------------------------------------ tempo
    void onOnsetFrame (const std::vector<std::complex<float>>& s)
    {
        const int N = onsetStft.size();
        const int kmax = std::min (N / 2, (int) (9000.0 * N / fs));
        const int kLow = std::max (2, (int) std::lround (180.0 * N / fs)), kMid = std::max (kLow + 1, (int) std::lround (2500.0 * N / fs));
        std::array<float, 3> flux { 0.f, 0.f, 0.f };               // low (kick/808), mid (snare/clap), high (hats)
        for (int k = 1; k <= kmax; ++k)
        {
            const float S = std::log1p (1000.f * std::abs (s[(size_t) k]) / (N / 4.f));
            const float d = S - prevS[(size_t) k];
            if (! first && d > 0) flux[(size_t) (k <= kLow ? 0 : k <= kMid ? 1 : 2)] += d;
            prevS[(size_t) k] = S;
        }
        first = false;
        env.push_back (flux);
        const size_t cap = (size_t) (onsetRate * 900.0);          // keep at most 15 minutes
        if (env.size() > cap) env.erase (env.begin(), env.begin() + (std::ptrdiff_t) (env.size() - cap));
    }

    void estimateTempo (Result& r) const
    {
        const size_t W = (size_t) (onsetRate * 60.0);
        if (env.size() < (size_t) (onsetRate * 6.0)) return;
        const size_t start = env.size() > W ? env.size() - W : 0;
        const size_t n = env.size() - start;
        const double minBpm = 55.0, maxBpm = 215.0;
        const size_t maxLag = (size_t) (8.0 * 60.0 / minBpm * onsetRate) + 3;   // 8 beats at the slowest tempo
        if (n < maxLag + (size_t) (onsetRate * 5.0)) return;      // need about 14 s of audio

        // one autocorrelation per band (kick / snare / hats), so hi-hats cannot drown out the drum pattern
        static const double bandW[3] = { 1.0, 1.0, 0.5 };
        std::vector<double> acf (maxLag + 1, 0.0);
        double wTotal = 0;
        for (int b = 0; b < 3; ++b)
        {
            std::vector<double> e (n);
            for (size_t i = 0; i < n; ++i) e[i] = env[start + i][(size_t) b];
            const int ma = (int) onsetRate;                       // remove slow trend (1 s moving average), keep positive part
            std::vector<double> cs (n + 1, 0.0);
            for (size_t i = 0; i < n; ++i) cs[i + 1] = cs[i] + e[i];
            for (size_t i = 0; i < n; ++i)
            {
                size_t a = i > (size_t) ma ? i - (size_t) ma : 0, c = std::min (n, i + (size_t) ma + 1);
                e[i] = std::max (0.0, e[i] - (cs[c] - cs[a]) / (double) (c - a));
            }
            double r0 = 0; for (size_t i = 0; i < n; ++i) r0 += e[i] * e[i];
            if (r0 <= 1e-9) continue;
            for (size_t l = 0; l <= maxLag; ++l)
            {
                double sum = 0; for (size_t i = 0; i + l < n; ++i) sum += e[i] * e[i + l];
                acf[l] += bandW[b] * sum / (double) (n - l) / (r0 / (double) n);
            }
            wTotal += bandW[b];
        }
        if (wTotal <= 0) return;
        for (auto& v : acf) v /= wTotal;
        auto at = [&] (double lag) { if (lag < 0 || lag >= (double) maxLag) return 0.0; size_t i = (size_t) lag; double f = lag - (double) i; return acf[i] * (1 - f) + acf[i + 1] * f; };

        // Comb over multiples of the beat period. Bar-level lags (4 and 8 beats) count most: a real tempo repeats
        // every bar, while a wrong "2/3 tempo" that only matches the hi-hats does not.
        static const int    ks[6] = { 1, 2, 3, 4, 6, 8 };
        static const double wk[6] = { 1.0, 0.7, 0.4, 1.0, 0.5, 0.8 };
        auto raw = [&] (double bpm)
        {
            const double L = 60.0 / bpm * onsetRate;
            double s = 0, ws = 0; for (int i = 0; i < 6; ++i) { s += wk[i] * at (ks[i] * L); ws += wk[i]; }
            return s / ws;
        };
        auto score = [&] (double bpm)
        {
            // flat prior between 85 and 175 BPM, gentle roll-off outside
            double o = 0; if (bpm < 85.0) o = std::log2 (bpm / 85.0); else if (bpm > 175.0) o = std::log2 (bpm / 175.0);
            return raw (bpm) * std::exp (-0.5 * (o / 0.35) * (o / 0.35));
        };
        double best = -1, bestB = 0, sum = 0; int cnt = 0;
        for (double b = minBpm; b <= maxBpm; b += 0.1) { double s = score (b); sum += s; ++cnt; if (s > best) { best = s; bestB = b; } }
        if (best <= 0) return;
        // average the plateau around the peak for a steadier decimal
        double wsum = 0, bsum = 0;
        for (double b = bestB - 0.6; b <= bestB + 0.6; b += 0.1) { double s = std::max (0.0, score (b) - 0.9 * best); wsum += s; bsum += s * b; }
        r.bpm = wsum > 0 ? bsum / wsum : bestB;
        r.bpmHalf = r.bpm / 2 >= 40 ? r.bpm / 2 : 0;
        r.bpmDouble = r.bpm * 2 <= 260 ? r.bpm * 2 : 0;
        const double meanS = sum / cnt;
        r.bpmConfidence = std::max (0.0, std::min (1.0, (best / std::max (meanS, 1e-9) - 1.5) / 3.5));
        r.bpmValid = true;
    }

    double fs, onsetRate = 0;
    Stft chromaStft, onsetStft;
    std::array<double, 12> chroma {};
    int chromaFrames = 0;
    std::vector<std::array<float, 3>> env;
    std::vector<float> prevS, magBuf;
    bool first = true;
    uint64_t samples = 0;
};
} // namespace kb
