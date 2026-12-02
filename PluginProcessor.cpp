#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace dmx;

namespace
{
    struct Preset
    {
        const char* name;
        int target; float lufs; float hp;
        float e1f, e1g;
        float e2f, e2g, e2q;
        float e3f, e3g, e3q;
        float e4f, e4g, e4q;
        float e5f, e5g;
        float bf, bt, br;
        float ct, cr, ca, cl, cm;
        float drive, ceil, lrel;
    };

    const Preset presets[] =
    {
        { "Init (Flat)",      6, -14, 20,   60, 0.0f,   220, 0.0f, 1.0f,  1200, 0.0f, 0.8f,  3500, 0.0f, 0.8f,  10000, 0.0f,  120, -20, 1.0f,  -14, 1.0f, 30, 150, 0.0f,  0, -1.0f,  80 },
        { "Club",             0,  -8, 25,   55, 1.5f,   250,-1.0f, 1.0f,  1500, 0.0f, 0.8f,  4000, 0.5f, 0.8f,  11000, 1.0f,  110, -20, 3.0f,  -14, 2.0f, 30, 150, 1.0f,  6, -0.8f,  80 },
        { "Radio",            1, -10, 30,   70,-1.0f,   300,-1.0f, 1.0f,  2000, 1.0f, 0.8f,  5000, 1.0f, 0.8f,  10000, 1.0f,  120, -20, 3.0f,  -16, 2.5f, 20, 120, 1.5f,  7, -1.0f,  70 },
        { "Vocals",           2, -12, 70,  120,-3.0f,   300,-1.5f, 1.2f,  2500, 1.5f, 0.9f,  5000, 1.5f, 0.9f,  12000, 1.5f,  160, -22, 2.5f,  -18, 2.5f, 15, 100, 1.5f,  5, -1.0f,  90 },
        { "iPad",             3, -11, 40,   80,-3.0f,   250, 1.5f, 1.0f,  1800, 1.5f, 0.8f,  4000, 1.0f, 0.8f,  10000, 0.0f,  130, -22, 4.0f,  -16, 2.5f, 25, 150, 1.5f,  6, -1.0f,  90 },
        { "Phone",            4, -10, 60,  100,-4.0f,   300, 2.0f, 1.0f,  2000, 2.0f, 0.8f,  4500, 1.0f, 0.8f,  10000,-1.0f,  150, -24, 4.0f,  -18, 3.0f, 15, 120, 2.0f,  7, -1.0f,  80 },
        { "Computer",         5, -11, 35,   70,-1.5f,   250, 1.0f, 1.0f,  1500, 1.0f, 0.8f,  4000, 0.5f, 0.8f,  11000, 0.0f,  120, -22, 3.0f,  -16, 2.2f, 25, 150, 1.0f,  5, -1.0f, 100 },
        { "Clean Streaming",  6, -14, 25,   60, 0.0f,   220, 0.0f, 1.0f,  1200, 0.0f, 0.8f,  3500, 0.0f, 0.8f,  10000, 0.0f,  120, -22, 2.0f,  -18, 1.5f, 30, 200, 0.5f,  3, -1.0f, 100 },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    float targetGr (int t)
    {
        static const float gr[7] = { 3.0f, 4.0f, 3.5f, 4.0f, 5.0f, 3.5f, 2.5f };
        return gr[juce::jlimit (0, 6, t)];
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout MasterProcessor::createLayout()
{
    using namespace juce;
    using PF = AudioParameterFloat;
    using Attr = AudioParameterFloatAttributes;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto addF = [&] (const String& id, const String& name, float lo, float hi, float step, float skew, float def, const String& unit)
    {
        l.add (std::make_unique<PF> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step, skew), def, Attr().withLabel (unit)));
    };

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autolevel", 1 }, "Auto Level", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target",
           StringArray { "Club", "Radio", "Vocals", "iPad", "Phone", "Computer", "Balanced" }, 6));
    addF ("targetlufs", "Target LUFS", -20.f, -5.f, 0.1f, 1.f, -14.f, "LUFS");
    addF ("hpf", "High-Pass", 20.f, 200.f, 1.f, 0.4f, 20.f, "Hz");

    const float fMin[5] = { 30, 100, 300, 1000, 3000 }, fMax[5] = { 300, 1000, 5000, 12000, 16000 },
                fDef[5] = { 60, 220, 1200, 3500, 10000 };
    for (int i = 0; i < 5; ++i)
    {
        const String b = "e" + String (i + 1);
        addF (b + "f", "EQ" + String (i + 1) + " Freq", fMin[i], fMax[i], 1.f, 0.4f, fDef[i], "Hz");
        addF (b + "g", "EQ" + String (i + 1) + " Gain", -12.f, 12.f, 0.1f, 1.f, 0.f, "dB");
        if (i >= 1 && i <= 3)
            addF (b + "q", "EQ" + String (i + 1) + " Q", 0.3f, 4.f, 0.01f, 0.5f, i == 1 ? 1.0f : 0.8f, "");
    }

    addF ("bassf", "Bass Freq", 60.f, 250.f, 1.f, 0.5f, 120.f, "Hz");
    addF ("basst", "Bass Threshold", -50.f, 0.f, 0.1f, 1.f, -20.f, "dB");
    addF ("bassr", "Bass Ratio", 1.f, 8.f, 0.1f, 0.6f, 1.f, ":1");
    addF ("cthr", "Comp Threshold", -40.f, 0.f, 0.1f, 1.f, -14.f, "dB");
    addF ("cratio", "Comp Ratio", 1.f, 10.f, 0.1f, 0.5f, 1.f, ":1");
    addF ("catk", "Comp Attack", 1.f, 100.f, 0.1f, 0.4f, 30.f, "ms");
    addF ("crel", "Comp Release", 20.f, 500.f, 1.f, 0.5f, 150.f, "ms");
    addF ("cmake", "Comp Makeup", 0.f, 12.f, 0.1f, 1.f, 0.f, "dB");
    addF ("drive", "Limiter Drive", 0.f, 20.f, 0.1f, 1.f, 0.f, "dB");
    addF ("ceil", "Ceiling", -3.f, 0.f, 0.1f, 1.f, -1.f, "dB");
    addF ("lrel", "Limiter Release", 10.f, 500.f, 1.f, 0.5f, 80.f, "ms");
    return l;
}

MasterProcessor::MasterProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto R = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pBypass = R ("bypass"); pAuto = R ("autolevel"); pTarget = R ("target"); pLufs = R ("targetlufs"); pHpf = R ("hpf");
    for (int i = 0; i < 5; ++i)
    {
        const juce::String b = "e" + juce::String (i + 1);
        pEF[i] = R (b + "f"); pEG[i] = R (b + "g");
        pEQ[i] = (i >= 1 && i <= 3) ? R (b + "q") : nullptr;
    }
    pBf = R ("bassf"); pBt = R ("basst"); pBr = R ("bassr");
    pCt = R ("cthr"); pCr = R ("cratio"); pCa = R ("catk"); pCl = R ("crel"); pCm = R ("cmake");
    pDrive = R ("drive"); pCeil = R ("ceil"); pLrel = R ("lrel");

    for (int k = 0; k < kN; ++k)
        anWin[(size_t) k] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / (float) (kN - 1));
    inHistory.assign (36000, 0.0f);
}

MasterProcessor::~MasterProcessor() { cancelPendingUpdate(); }

bool MasterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && out == l.getMainInputChannelSet();
}

void MasterProcessor::prepareToPlay (double sampleRate, int)
{
    lookW = juce::jmax (2, (int) (0.003 * sampleRate));
    delayLen = lookW - 1;
    tRing.assign ((size_t) lookW, 1.0f);
    mnRing.assign ((size_t) lookW, 1.0f);
    tPos = mPos = delayPos = 0;
    for (int c = 0; c < 2; ++c)
    {
        limDelay[c].assign ((size_t) delayLen, 0.0f);
        dryDelay[c].assign ((size_t) delayLen, 0.0f);
    }
    relState = 1.0f;
    bypassMix = pBypass->load() > 0.5f ? 1.0f : 0.0f;
    setLatencySamples (delayLen);

    for (auto* b : { &hpf, &eqF[0], &eqF[1], &eqF[2], &eqF[3], &eqF[4], &bassLP, &scHP }) b->reset();
    scHP.makeHighPass (sampleRate, 100.0, 0.707);
    bassEnv = compEnv = -100.0f;
    autoOffset = 0.0f;

    outMeter.prepare (sampleRate);
    inMeter.prepare (sampleRate);
    inMeter.setHistory (inHistory.data(), (int) inHistory.size());
}

void MasterProcessor::copyScope (bool output, float* dest, int num) const
{
    const int end = scopeWrite.load();
    const auto& a = output ? scopeOut : scopeIn;
    for (int i = 0; i < num; ++i)
        dest[i] = a[(size_t) (((unsigned) (end - num + i)) & (unsigned) (kScope - 1))];
}

void MasterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    const double sr = getSampleRate();
    float* d[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    if (analysisState.load() == 1)
        runAnalysis (d, numCh, n);

    // ---- per-block settings ----
    const double nyq = sr * 0.45;
    hpf.makeHighPass (sr, juce::jmin ((double) pHpf->load(), nyq), 0.707);
    eqF[0].makeLowShelf  (sr, juce::jmin ((double) pEF[0]->load(), nyq), 0.707, pEG[0]->load());
    for (int i = 1; i <= 3; ++i)
        eqF[i].makePeak (sr, juce::jmin ((double) pEF[i]->load(), nyq), pEQ[i]->load(), pEG[i]->load());
    eqF[4].makeHighShelf (sr, juce::jmin ((double) pEF[4]->load(), nyq), 0.707, pEG[4]->load());
    bassLP.makeLowPass (sr, pBf->load(), 0.707);

    const float bThr = pBt->load(), bRat = juce::jmax (1.0f, pBr->load());
    const float bAtk = std::exp (-1.0f / (0.010f * (float) sr)), bRel = std::exp (-1.0f / (0.120f * (float) sr));
    const float cThr = pCt->load(), cRat = juce::jmax (1.0f, pCr->load());
    const float cAtk = std::exp (-1.0f / (juce::jmax (0.1f, pCa->load()) * 0.001f * (float) sr));
    const float cRel = std::exp (-1.0f / (juce::jmax (1.0f, pCl->load()) * 0.001f * (float) sr));
    const float cSlope = 1.0f - 1.0f / cRat;
    const float cMake = juce::Decibels::decibelsToGain (pCm->load());
    const float driveDb = juce::jlimit (0.0f, 24.0f, pDrive->load() + (pAuto->load() > 0.5f ? autoOffset : 0.0f));
    const float drive = juce::Decibels::decibelsToGain (driveDb);
    const float ceilLin = juce::Decibels::decibelsToGain (pCeil->load());
    const float limRelC = std::exp (-1.0f / (juce::jmax (1.0f, pLrel->load()) * 0.001f * (float) sr));
    const float bypTarget = pBypass->load() > 0.5f ? 1.0f : 0.0f;
    const float bypStep = 1.0f / (0.005f * (float) sr);
    constexpr float knee = 6.0f;

    // re-sum limiter ring to avoid drift
    { double s = 0.0; for (float v : mnRing) s += v; mnSum = s; }

    int scopeW = scopeWrite.load();
    float maxCompGr = 0.f, maxBassGr = 0.f, minG = 1.f, peak = 0.f;

    for (int i = 0; i < n; ++i)
    {
        float x[2] = { 0.f, 0.f }, s[2] = { 0.f, 0.f };
        for (int ch = 0; ch < numCh; ++ch) x[ch] = d[ch][i];

        scopeIn[(size_t) (scopeW & (kScope - 1))] = numCh > 1 ? 0.5f * (x[0] + x[1]) : x[0];

        // HPF + parametric EQ
        for (int ch = 0; ch < numCh; ++ch)
        {
            double v = hpf.process (ch, (double) x[ch]);
            for (int b = 0; b < 5; ++b) v = eqF[b].process (ch, v);
            s[ch] = (float) v;
        }

        // bass control: compress only the low band, rest untouched (perfect-sum split)
        float low[2] = { 0.f, 0.f }, lvl = 0.f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            low[ch] = (float) bassLP.process (ch, (double) s[ch]);
            lvl = juce::jmax (lvl, std::abs (low[ch]));
        }
        {
            const float ldb = juce::Decibels::gainToDecibels (lvl, -100.0f);
            bassEnv = ldb > bassEnv ? ldb + bAtk * (bassEnv - ldb) : ldb + bRel * (bassEnv - ldb);
            const float over = bassEnv - bThr;
            const float gr = over > 0.0f ? over * (1.0f - 1.0f / bRat) : 0.0f;
            maxBassGr = juce::jmax (maxBassGr, gr);
            const float bg = juce::Decibels::decibelsToGain (-gr);
            for (int ch = 0; ch < numCh; ++ch) s[ch] += (bg - 1.0f) * low[ch];
        }

        // bus compressor (linked, sidechain high-passed at 100 Hz)
        float sc = 0.f;
        for (int ch = 0; ch < numCh; ++ch)
            sc = juce::jmax (sc, std::abs ((float) scHP.process (ch, (double) s[ch])));
        {
            const float cdb = juce::Decibels::gainToDecibels (sc, -100.0f);
            compEnv = cdb > compEnv ? cdb + cAtk * (compEnv - cdb) : cdb + cRel * (compEnv - cdb);
            const float over = compEnv - cThr;
            float red;
            if (over <= -knee * 0.5f)     red = 0.0f;
            else if (over >= knee * 0.5f) red = over * cSlope;
            else { const float t = over + knee * 0.5f; red = (t * t) / (2.0f * knee) * cSlope; }
            maxCompGr = juce::jmax (maxCompGr, red);
            const float g = juce::Decibels::decibelsToGain (-red) * cMake * drive;
            for (int ch = 0; ch < numCh; ++ch) s[ch] *= g;
        }

        // lookahead limiter gain
        float pk = std::abs (s[0]);
        if (numCh > 1) pk = juce::jmax (pk, std::abs (s[1]));
        const float t = pk > ceilLin ? ceilLin / pk : 1.0f;
        tRing[(size_t) tPos] = t; tPos = (tPos + 1) % lookW;
        float mn = 1.0f;
        for (int k = 0; k < lookW; ++k) mn = juce::jmin (mn, tRing[(size_t) k]);
        mnSum += (double) mn - (double) mnRing[(size_t) mPos];
        mnRing[(size_t) mPos] = mn; mPos = (mPos + 1) % lookW;
        const float avg = (float) (mnSum / (double) lookW);
        relState = avg < relState ? avg : avg + limRelC * (relState - avg);
        const float g = relState;
        minG = juce::jmin (minG, g);

        // delay audio to line up with the limiter lookahead, bypass crossfade
        bypassMix += juce::jlimit (-bypStep, bypStep, bypTarget - bypassMix);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float dl = limDelay[ch][(size_t) delayPos];
            limDelay[ch][(size_t) delayPos] = s[ch];
            const float dry = dryDelay[ch][(size_t) delayPos];
            dryDelay[ch][(size_t) delayPos] = x[ch];
            const float wet = juce::jlimit (-ceilLin, ceilLin, dl * g);
            const float o = wet * (1.0f - bypassMix) + dry * bypassMix;
            d[ch][i] = o;
            peak = juce::jmax (peak, std::abs (o));
        }
        delayPos = (delayPos + 1) % delayLen;

        scopeOut[(size_t) (scopeW & (kScope - 1))] = numCh > 1 ? 0.5f * (d[0][i] + d[1][i]) : d[0][i];
        ++scopeW;
    }
    scopeWrite.store (scopeW);

    peakDb.store (juce::Decibels::gainToDecibels (peak, -100.0f));
    compGr.store (maxCompGr); bassGr.store (maxBassGr);
    limGr.store (-juce::Decibels::gainToDecibels (minG, -100.0f));

    // loudness + slow auto level rider
    const int bins = outMeter.process (d[0], numCh > 1 ? d[1] : nullptr, n);
    if (pAuto->load() > 0.5f && bins > 0 && outMeter.isShortTermFull()
        && outMeter.getShortTerm() > -50.0f && outMeter.getMomentary() > -50.0f)
    {
        const float err = pLufs->load() - outMeter.getShortTerm();
        autoOffset = juce::jlimit (-20.0f, 20.0f, autoOffset + juce::jlimit (-0.03f, 0.03f, 0.01f * err) * (float) bins);
    }
}

// ------------------------------------------------------------------ analysis
void MasterProcessor::startAnalysis()
{
    if (analysisState.load() != 0) return;
    std::fill (std::begin (bandAcc), std::end (bandAcc), 0.0);
    lowSumSq = 0.0; lowCount = 0; activeSeconds = 0.0;
    bandFrames = 0; framePeakCount = 0; anFill = 0; hopCount = 0;
    hopPeak = hopLowSq = hopMonoSq = 0.f;
    inMeter.reset();
    inMeter.setHistory (inHistory.data(), (int) inHistory.size());
    anLow.reset();
    anLow.makeLowPass (getSampleRate(), pBf->load(), 0.707);
    stopRequested.store (false);
    analysisProgress.store (0.f);
    statusText = "Listening... press play on your mix (about 20 seconds of music is plenty).";
    analysisState.store (1);
}

void MasterProcessor::runAnalysis (float* const* d, int numCh, int n)
{
    inMeter.process (d[0], numCh > 1 ? d[1] : nullptr, n);

    constexpr int N = kN, H = kN / 2;
    const double srate = getSampleRate();

    for (int i = 0; i < n; ++i)
    {
        const float l = d[0][i], r = numCh > 1 ? d[1][i] : l;
        const float mono = 0.5f * (l + r);
        anBuf[(size_t) anFill++] = mono;
        hopPeak = juce::jmax (hopPeak, std::abs (l), std::abs (r));
        const float lo = (float) anLow.process (0, (double) mono);
        hopLowSq += lo * lo;
        hopMonoSq += mono * mono;
        ++hopCount;

        if (anFill >= N)
        {
            const float rms = std::sqrt (hopMonoSq / (float) hopCount);
            if (rms > 0.003f)   // roughly -50 dBFS: ignore silence / gaps
            {
                for (int k = 0; k < N; ++k) anData[(size_t) k] = anBuf[(size_t) k] * anWin[(size_t) k];
                std::fill (anData.begin() + N, anData.end(), 0.0f);
                anFft.performFrequencyOnlyForwardTransform (anData.data());
                for (int k = 0; k <= N / 2; ++k)
                {
                    const float a = anData[(size_t) k] / ((float) N * 0.25f);
                    anPow[(size_t) k] = a * a;
                }
                for (int b = 0; b < kNumBands; ++b)
                    bandAcc[b] += (double) bandEnergy (anPow.data(), N / 2 + 1, N, srate, bandCentres()[b], 1.0 / 3.0);
                ++bandFrames;
                if (framePeakCount < (int) framePeaks.size()) framePeaks[(size_t) framePeakCount++] = hopPeak;
                lowSumSq += (double) hopLowSq;
                lowCount += hopCount;
                activeSeconds += (double) hopCount / srate;
            }
            std::copy (anBuf.begin() + H, anBuf.end(), anBuf.begin());
            anFill = H; hopCount = 0; hopPeak = hopLowSq = hopMonoSq = 0.f;
        }
    }

    analysisProgress.store ((float) juce::jmin (1.0, activeSeconds / 20.0));
    if (activeSeconds >= 20.0 || stopRequested.load())
    {
        analysisState.store (2);
        triggerAsyncUpdate();
    }
}

void MasterProcessor::handleAsyncUpdate()
{
    applyAnalysis();
    analysisState.store (0);
}

void MasterProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void MasterProcessor::applyAnalysis()
{
    if (activeSeconds < 2.0 || bandFrames < 4)
    {
        statusText = "Not enough music heard. Press play on the mix and tap Analyze again.";
        return;
    }

    const int target = (int) pTarget->load();
    float tgt[kNumBands], rel[kNumBands], diff[kNumBands], sm[kNumBands];
    getTargetCurve (target, tgt);

    float meanRel = 0.f, meanT = 0.f;
    for (int b = 0; b < kNumBands; ++b)
        rel[b] = 10.0f * std::log10 (juce::jmax ((float) (bandAcc[b] / bandFrames), 1.0e-20f));
    for (int b = 10; b <= 21; ++b) { meanRel += rel[b]; meanT += tgt[b]; }
    meanRel /= 12.f; meanT /= 12.f;
    for (int b = 0; b < kNumBands; ++b) diff[b] = (tgt[b] - meanT) - (rel[b] - meanRel);
    for (int b = 0; b < kNumBands; ++b)
        sm[b] = 0.25f * diff[juce::jmax (0, b - 1)] + 0.5f * diff[b] + 0.25f * diff[juce::jmin (kNumBands - 1, b + 1)];

    auto avg = [&] (int a, int b) { float s = 0.f; for (int i = a; i <= b; ++i) s += sm[i]; return s / (float) (b - a + 1); };
    const float want[5] = { avg (3, 7), avg (7, 13), avg (13, 19), avg (19, 24), avg (25, 28) };
    const float lim[5][2] = { { -5.f, 3.5f }, { -4.f, 3.f }, { -3.f, 3.f }, { -4.f, 2.5f }, { -4.f, 2.5f } };
    const float freqs[5] = { 60.f, 220.f, 1200.f, 3500.f, 10000.f };
    float gains[5];
    for (int i = 0; i < 5; ++i)
    {
        gains[i] = std::round (juce::jlimit (lim[i][0], lim[i][1], 0.7f * want[i]) * 10.f) / 10.f;
        setParam ("e" + juce::String (i + 1) + "f", freqs[i]);
        setParam ("e" + juce::String (i + 1) + "g", gains[i]);
    }

    // loudness + dynamics
    double lufsIn = LoudnessMeter::integratedLufs (inHistory.data(), inMeter.getHistoryCount());
    if (lufsIn < -60.0) lufsIn = -20.0;

    std::vector<float> pk (framePeaks.begin(), framePeaks.begin() + framePeakCount);
    std::sort (pk.begin(), pk.end());
    const float peakLin = pk.empty() ? 0.5f : pk[(size_t) (0.95 * (double) (pk.size() - 1))];
    const float peakDbIn = juce::Decibels::gainToDecibels (peakLin, -60.0f);

    float ratio = pCr->load(); if (ratio < 1.3f) ratio = 2.0f;
    const float gr = targetGr (target);
    const float thr = juce::jlimit (-36.0f, -3.0f, peakDbIn - gr / (1.0f - 1.0f / ratio));
    setParam ("cratio", ratio);
    setParam ("cthr", std::round (thr * 10.f) / 10.f);
    setParam ("cmake", std::round (juce::jlimit (0.0f, 6.0f, 0.4f * gr) * 10.f) / 10.f);

    // bass control
    const double lowRmsDb = 10.0 * std::log10 (juce::jmax (1.0e-12, lowSumSq / (double) juce::jmax (1LL, lowCount)));
    float bRatio = pBr->load(); if (bRatio < 1.5f) bRatio = 3.0f;
    const float excess = -avg (3, 7);
    if (excess > 2.0f) bRatio = juce::jmin (6.0f, bRatio + (excess - 2.0f) * 0.3f);
    setParam ("basst", std::round (juce::jlimit (-45.0f, -6.0f, (float) lowRmsDb + 3.0f) * 10.f) / 10.f);
    setParam ("bassr", std::round (bRatio * 10.f) / 10.f);

    // limiter drive toward target loudness, then the auto-level rider fine-tunes it
    const float tLufs = pLufs->load();
    setParam ("drive", std::round (juce::jlimit (0.0f, 20.0f, tLufs - (float) lufsIn) * 10.f) / 10.f);
    setParam ("autolevel", 1.0f);
    autoOffset = 0.0f;

    statusText = "Done. Input " + juce::String (lufsIn, 1) + " LUFS, mastering toward " + juce::String (tLufs, 1)
               + " LUFS. EQ: low " + juce::String (gains[0], 1) + ", low-mid " + juce::String (gains[1], 1)
               + ", mid " + juce::String (gains[2], 1) + ", hi-mid " + juce::String (gains[3], 1)
               + ", high " + juce::String (gains[4], 1) + " dB.";
}

// ------------------------------------------------------------------ presets / state
int MasterProcessor::getNumPrograms() { return numPresets; }
const juce::String MasterProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, numPresets) ? presets[i].name : "";
}

void MasterProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentPreset = index;
    const auto& p = presets[index];
    setParam ("target", (float) p.target); setParam ("targetlufs", p.lufs); setParam ("hpf", p.hp);
    setParam ("e1f", p.e1f); setParam ("e1g", p.e1g);
    setParam ("e2f", p.e2f); setParam ("e2g", p.e2g); setParam ("e2q", p.e2q);
    setParam ("e3f", p.e3f); setParam ("e3g", p.e3g); setParam ("e3q", p.e3q);
    setParam ("e4f", p.e4f); setParam ("e4g", p.e4g); setParam ("e4q", p.e4q);
    setParam ("e5f", p.e5f); setParam ("e5g", p.e5g);
    setParam ("bassf", p.bf); setParam ("basst", p.bt); setParam ("bassr", p.br);
    setParam ("cthr", p.ct); setParam ("cratio", p.cr); setParam ("catk", p.ca);
    setParam ("crel", p.cl); setParam ("cmake", p.cm);
    setParam ("drive", p.drive); setParam ("ceil", p.ceil); setParam ("lrel", p.lrel);
    setParam ("autolevel", 0.0f);
    autoOffset = 0.0f;
}

void MasterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void MasterProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, numPresets - 1, (int) tree.getProperty ("preset", 0));
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* MasterProcessor::createEditor() { return new MasterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasterProcessor(); }
