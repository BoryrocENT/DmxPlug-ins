#pragma once
#include <JuceHeader.h>
#include "Dsp.h"

class MasterProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    MasterProcessor();
    ~MasterProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DMX Mastering"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // one-touch analysis (message thread)
    void startAnalysis();
    void finishAnalysisNow() { stopRequested.store (true); }
    int getAnalysisState() const { return analysisState.load(); }   // 0 idle, 1 listening, 2 applying
    float getAnalysisProgress() const { return analysisProgress.load(); }
    juce::String statusText { "Ready. Pick a preset or tap Analyze while your mix plays." };

    // meters
    float getMomentary() const { return outMeter.getMomentary(); }
    float getShortTerm() const { return outMeter.getShortTerm(); }
    float getPeakDb() const { return peakDb.load(); }
    float getCompGr() const { return compGr.load(); }
    float getBassGr() const { return bassGr.load(); }
    float getLimGr() const { return limGr.load(); }
    void copyScope (bool output, float* dest, int num) const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleAsyncUpdate() override;
    void runAnalysis (float* const* d, int numCh, int n);
    void applyAnalysis();
    void setParam (const juce::String& id, float value);

    // parameters
    std::atomic<float> *pBypass, *pAuto, *pTarget, *pLufs, *pHpf;
    std::atomic<float> *pEF[5], *pEG[5], *pEQ[5];
    std::atomic<float> *pBf, *pBt, *pBr, *pCt, *pCr, *pCa, *pCl, *pCm, *pDrive, *pCeil, *pLrel;

    // processing state
    dmx::Biquad hpf, eqF[5], bassLP, scHP;
    float bassEnv = -100.f, compEnv = -100.f;

    // lookahead limiter
    int lookW = 144, delayLen = 143, tPos = 0, mPos = 0, delayPos = 0;
    std::vector<float> tRing, mnRing;
    std::vector<float> limDelay[2], dryDelay[2];
    float relState = 1.0f, bypassMix = 0.0f;
    double mnSum = 0.0;

    // meters
    dmx::LoudnessMeter outMeter, inMeter;
    std::atomic<float> peakDb { -100.f }, compGr { 0.f }, bassGr { 0.f }, limGr { 0.f };
    float autoOffset = 0.0f;

    static constexpr int kScope = 16384;
    std::array<float, kScope> scopeIn {}, scopeOut {};
    std::atomic<int> scopeWrite { 0 };

    // analysis
    static constexpr int kN = 8192;
    std::atomic<int> analysisState { 0 };
    std::atomic<bool> stopRequested { false };
    std::atomic<float> analysisProgress { 0.f };
    juce::dsp::FFT anFft { 13 };
    std::array<float, kN> anBuf {}, anWin {};
    std::array<float, 2 * kN> anData {};
    std::array<float, kN / 2 + 1> anPow {};
    std::array<float, 8192> framePeaks {};
    std::vector<float> inHistory;
    dmx::Biquad anLow;
    double bandAcc[dmx::kNumBands] {};
    double lowSumSq = 0.0, activeSeconds = 0.0;
    long long lowCount = 0;
    int bandFrames = 0, framePeakCount = 0, anFill = 0, hopCount = 0;
    float hopPeak = 0.f, hopLowSq = 0.f, hopMonoSq = 0.f;

    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterProcessor)
};
