#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>

namespace dmx
{
constexpr int kNumBands = 29;   // 1/3-octave analysis bands, 25 Hz .. 16 kHz

inline const float* bandCentres()
{
    static const float c[kNumBands] = { 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630,
                                        800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000,
                                        10000, 12500, 16000 };
    return c;
}

// Target tonal balance (dB per 1/3-octave band, relative to the mids).
// 0 Club, 1 Radio, 2 Vocals, 3 iPad, 4 Phone, 5 Computer, 6 Balanced
inline void getTargetCurve (int target, float* out)
{
    static const float base[kNumBands] = {
        -16, -13, -9, -6, -4, -3, -3, -3, -3, -3,
        -3, -3, -3, -2.5f, -2, -1.5f, -1.5f, -1.5f, -2, -2.5f,
        -3, -3.5f, -4.5f, -5.5f, -6.5f, -8, -10, -12.5f, -16 };

    static const float delta[7][kNumBands] = {
        // Club: weighty-but-tight sub, clean low mids, extra air
        { 3, 4, 4, 3.5f, 3, 2, 1, 0, 0, -0.5f,
          -1, -1, -0.5f, 0, 0, 0, 0, 0, 0, 0.5f,
          0.5f, 0.5f, 0.5f, 1, 1, 1, 1, 1, 0.5f },
        // Radio: less sub, forward upper mids
        { -4, -4, -3, -2, -1, 0, 0, 0, 0, 0,
          0, 0, 0, 0, 0, 0.5f, 0.5f, 1, 1, 1,
          1, 1, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0, 0 },
        // Vocals: vocal-forward, lean low end, presence + air
        { -8, -8, -7, -6, -5, -4, -3, -2, -1, -1,
          -0.5f, 0, 0, 0, 0.5f, 1, 1.5f, 2, 2, 2,
          2, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1, 0.5f, 0 },
        // iPad: small speakers, low end moved up into low-mids
        { -12, -12, -11, -10, -8, -6, -4, -2, 0, 1,
          2, 2, 1.5f, 1, 1, 1, 1.5f, 1.5f, 1.5f, 1.5f,
          1, 1, 0.5f, 0, 0, 0, 0, -0.5f, -1 },
        // Phone: tiny speaker, voice-band emphasis, tamed top
        { -16, -16, -15, -14, -12, -10, -8, -5, -2, 0,
          1.5f, 2.5f, 3, 2.5f, 2, 2, 2, 2.5f, 2.5f, 2,
          1.5f, 1, 0.5f, 0, -0.5f, -1, -1.5f, -2, -3 },
        // Computer: laptop/desktop speakers
        { -10, -10, -9, -8, -6, -4, -2, -1, 0, 1,
          1.5f, 1.5f, 1, 0.5f, 0.5f, 0.5f, 1, 1, 1, 1,
          0.5f, 0.5f, 0, 0, 0, 0, 0, -0.5f, -1 },
        // Balanced
        { 0 }
    };

    const int t = juce::jlimit (0, 6, target);
    for (int i = 0; i < kNumBands; ++i)
        out[i] = base[i] + delta[t][i];
}

// Energy in a fractional-octave band around fc, from a power spectrum (amplitude^2 per bin)
inline float bandEnergy (const float* power, int numBins, int fftSize, double sr, double fc, double octWidth)
{
    const double binHz = sr / (double) fftSize;
    const double fl = fc * std::pow (2.0, -octWidth * 0.5);
    const double fu = fc * std::pow (2.0,  octWidth * 0.5);
    constexpr int M = 5;
    double acc = 0.0;
    for (int m = 0; m < M; ++m)
    {
        const double f = fl * std::pow (fu / fl, (m + 0.5) / M);
        const double pos = f / binHz;
        int i0 = juce::jlimit (0, numBins - 2, (int) pos);
        const double fr = juce::jlimit (0.0, 1.0, pos - i0);
        acc += (double) power[i0] * (1.0 - fr) + (double) power[i0 + 1] * fr;
    }
    const double psd = acc / M;
    return (float) (psd * (fu - fl) / binHz);
}

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] = { 0, 0 }, z2[2] = { 0, 0 };

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    inline double process (int ch, double x) noexcept
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void setRaw (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    void makePeak (double sr, double f, double q, double gDb)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q), A = std::pow (10.0, gDb / 40.0);
        setRaw (1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
    }
    void makeLowShelf (double sr, double f, double q, double gDb)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q), A = std::pow (10.0, gDb / 40.0), be = 2.0 * std::sqrt (A) * al;
        setRaw (A * ((A + 1) - (A - 1) * c + be), 2.0 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - be),
                (A + 1) + (A - 1) * c + be, -2.0 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - be);
    }
    void makeHighShelf (double sr, double f, double q, double gDb)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q), A = std::pow (10.0, gDb / 40.0), be = 2.0 * std::sqrt (A) * al;
        setRaw (A * ((A + 1) + (A - 1) * c + be), -2.0 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - be),
                (A + 1) - (A - 1) * c + be, 2.0 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - be);
    }
    void makeHighPass (double sr, double f, double q)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q);
        setRaw ((1 + c) * 0.5, -(1 + c), (1 + c) * 0.5, 1 + al, -2.0 * c, 1 - al);
    }
    void makeLowPass (double sr, double f, double q)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / (2.0 * q);
        setRaw ((1 - c) * 0.5, 1 - c, (1 - c) * 0.5, 1 + al, -2.0 * c, 1 - al);
    }

    // ITU-R BS.1770 K-weighting stages
    void makeKShelf (double sr)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        setRaw (Vh + Vb * K / Q + K * K, 2.0 * (K * K - Vh), Vh - Vb * K / Q + K * K,
                a0, 2.0 * (K * K - 1.0), 1.0 - K / Q + K * K);
    }
    void makeKHighPass (double sr)
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
        const double a0 = 1.0 + K / Q + K * K;
        setRaw (1.0, -2.0, 1.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0);
    }
};

// Momentary (400 ms) and short-term (3 s) loudness in LUFS
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        binLen = juce::jmax (1, (int) (0.1 * sampleRate));
        shelf.makeKShelf (sampleRate);
        hp.makeKHighPass (sampleRate);
        reset();
    }

    void reset()
    {
        shelf.reset(); hp.reset();
        ring.fill (0.0);
        ringPos = 0; filled = 0; acc = 0.0; cnt = 0; historyCount = 0;
        momentary.store (-100.0f); shortTerm.store (-100.0f);
    }

    void setHistory (float* buf, int cap) { history = buf; historyCap = cap; historyCount = 0; }
    int getHistoryCount() const { return historyCount; }
    bool isShortTermFull() const { return filled >= 30; }
    float getMomentary() const { return momentary.load(); }
    float getShortTerm() const { return shortTerm.load(); }

    // returns number of 100 ms bins completed in this call
    int process (const float* l, const float* r, int n)
    {
        int bins = 0;
        for (int i = 0; i < n; ++i)
        {
            double k = hp.process (0, shelf.process (0, (double) l[i]));
            double e = k * k;
            if (r != nullptr)
            {
                const double k2 = hp.process (1, shelf.process (1, (double) r[i]));
                e += k2 * k2;
            }
            acc += e;
            if (++cnt >= binLen) { endBin(); ++bins; }
        }
        return bins;
    }

    static double toLufs (double e) { return -0.691 + 10.0 * std::log10 (juce::jmax (e, 1.0e-12)); }

    static double integratedLufs (const float* h, int n)
    {
        double sum = 0.0; int c = 0;
        for (int i = 0; i < n; ++i)
            if (toLufs (h[i]) > -70.0) { sum += h[i]; ++c; }
        if (c == 0) return -100.0;
        const double gate = toLufs (sum / c) - 10.0;
        double s2 = 0.0; int c2 = 0;
        for (int i = 0; i < n; ++i)
            if (toLufs (h[i]) > gate) { s2 += h[i]; ++c2; }
        return c2 > 0 ? toLufs (s2 / c2) : -100.0;
    }

private:
    void endBin()
    {
        ring[(size_t) ringPos] = acc / (double) cnt;
        ringPos = (ringPos + 1) % 30;
        filled = juce::jmin (filled + 1, 30);
        acc = 0.0; cnt = 0;

        const int mN = juce::jmin (filled, 4);
        double m = 0.0;
        for (int i = 1; i <= mN; ++i) m += ring[(size_t) ((ringPos - i + 30) % 30)];
        m /= mN;
        momentary.store ((float) toLufs (m));

        double s = 0.0;
        for (int i = 0; i < filled; ++i) s += ring[(size_t) i];
        shortTerm.store ((float) toLufs (s / filled));

        if (history != nullptr && filled >= 4 && historyCount < historyCap)
            history[historyCount++] = (float) m;
    }

    Biquad shelf, hp;
    std::array<double, 30> ring {};
    int ringPos = 0, filled = 0, binLen = 4800, cnt = 0;
    double acc = 0.0;
    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f };
    float* history = nullptr;
    int historyCap = 0, historyCount = 0;
};
} // namespace dmx
