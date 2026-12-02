#pragma once
#include "PluginProcessor.h"

//==============================================================================
// Spectrum + loudness display
class SpectrumView : public juce::Component, private juce::Timer
{
public:
    static constexpr int kBands = 64, N = 4096;

    explicit SpectrumView (MasterProcessor& p);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void computeBands (bool output, std::array<float, kBands>& dbOut);

    MasterProcessor& proc;
    juce::dsp::FFT fft;
    std::array<float, N> hann {};
    std::array<float, 2 * N> buf {};
    std::array<float, N / 2 + 1> pw {};
    std::array<float, kBands> outDb {}, inDb {}, centres {};
    float octWidth = 0.15f, peakHold = -100.f;
};

//==============================================================================
class MasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MasterEditor (MasterProcessor&);
    ~MasterEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAtt> att;
    };

    void timerCallback() override;
    void addKnob (Knob&, const juce::String& name, const juce::String& id);
    void place (Knob& k, int x, int y) { k.slider.setBounds (x, y, 70, 68); }

    MasterProcessor& proc;
    SpectrumView spectrum;

    juce::ComboBox presetBox, targetBox;
    juce::Label presetLabel, targetLabel, statusLabel;
    juce::TextButton analyzeBtn { "ANALYZE & MASTER" };
    juce::ToggleButton bypassBtn { "Bypass (A/B)" }, autoBtn { "Auto Level to Target" };
    std::unique_ptr<ComboAtt> targetAtt;
    std::unique_ptr<ButtonAtt> bypassAtt, autoAtt;

    Knob eF[5], eG[5], eQ[5];
    Knob hpf, bf, bt, br, ct, cr, ca, cl, cm, drive, ceil, lrel, lufs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterEditor)
};
