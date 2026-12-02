#include "PluginEditor.h"

namespace
{
    const juce::Colour kBg      (0xff101216);
    const juce::Colour kPanel   (0xff1a1d23);
    const juce::Colour kAmber   (0xffe8a33d);
    const juce::Colour kTeal    (0xff4fd1c5);
}

//==============================================================================
SpectrumView::SpectrumView (MasterProcessor& p) : proc (p), fft (12)
{
    for (int k = 0; k < N; ++k)
        hann[(size_t) k] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / (float) (N - 1));
    for (int b = 0; b < kBands; ++b)
        centres[(size_t) b] = (float) (25.0 * std::pow (18000.0 / 25.0, (double) b / (kBands - 1)));
    octWidth = (float) (std::log2 (18000.0 / 25.0) / (kBands - 1));
    outDb.fill (-120.f);
    inDb.fill (-120.f);
    startTimerHz (30);
}

void SpectrumView::computeBands (bool output, std::array<float, kBands>& dbOut)
{
    proc.copyScope (output, buf.data(), N);
    for (int k = 0; k < N; ++k) buf[(size_t) k] *= hann[(size_t) k];
    std::fill (buf.begin() + N, buf.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (buf.data());
    for (int k = 0; k <= N / 2; ++k)
    {
        const float a = buf[(size_t) k] / ((float) N * 0.25f);
        pw[(size_t) k] = a * a;
    }
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0;
    for (int b = 0; b < kBands; ++b)
    {
        const float e = dmx::bandEnergy (pw.data(), N / 2 + 1, N, sr, centres[(size_t) b], octWidth);
        const float db = 10.0f * std::log10 (e + 1.0e-12f);
        auto& o = dbOut[(size_t) b];
        o = db > o ? db : o * 0.85f + db * 0.15f;
    }
}

void SpectrumView::timerCallback()
{
    computeBands (true, outDb);
    computeBands (false, inDb);
    peakHold = juce::jmax (proc.getPeakDb(), peakHold - 0.5f);
    repaint();
}

void SpectrumView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0d10));
    g.fillRoundedRectangle (area, 6.f);

    auto inner = area.reduced (8.f);
    auto meters = inner.removeFromRight (170.f);
    inner.removeFromRight (10.f);
    auto plot = inner.withTrimmedLeft (30.f).withTrimmedBottom (16.f);

    constexpr float topDb = -10.f, botDb = -100.f;
    auto fx = [&] (double f) { return plot.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * plot.getWidth(); };
    auto dy = [&] (float db)
    {
        const float c = juce::jlimit (botDb, topDb, db);
        return plot.getY() + (topDb - c) / (topDb - botDb) * plot.getHeight();
    };

    // grid
    g.setFont (11.f);
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (juce::Colour (0xff22262e));
        g.drawVerticalLine ((int) fx (f), plot.getY(), plot.getBottom());
        g.setColour (juce::Colours::grey);
        g.drawText (f >= 1000 ? juce::String (f / 1000.0, 0) + "k" : juce::String ((int) f),
                    (int) fx (f) - 20, (int) plot.getBottom() + 1, 40, 14, juce::Justification::centred);
    }
    for (int db = -20; db >= -80; db -= 20)
    {
        g.setColour (juce::Colour (0xff22262e));
        g.drawHorizontalLine ((int) dy ((float) db), plot.getX(), plot.getRight());
        g.setColour (juce::Colours::grey);
        g.drawText (juce::String (db), (int) area.getX() + 2, (int) dy ((float) db) - 7, 28, 14, juce::Justification::right);
    }

    // input (grey fill)
    juce::Path inPath, outPath, tgtPath;
    inPath.startNewSubPath (fx (centres[0]), plot.getBottom());
    for (int b = 0; b < kBands; ++b) inPath.lineTo (fx (centres[(size_t) b]), dy (inDb[(size_t) b]));
    inPath.lineTo (fx (centres[kBands - 1]), plot.getBottom());
    inPath.closeSubPath();
    g.setColour (juce::Colour (0x30aab4c8));
    g.fillPath (inPath);

    // target curve, anchored to the output's mid level
    {
        float tgt[dmx::kNumBands];
        dmx::getTargetCurve ((int) proc.apvts.getRawParameterValue ("target")->load(), tgt);
        const float* fc = dmx::bandCentres();
        float disp[kBands];
        for (int b = 0; b < kBands; ++b)
        {
            const float f = centres[(size_t) b];
            int i = 0;
            while (i < dmx::kNumBands - 2 && fc[i + 1] < f) ++i;
            const float t = juce::jlimit (0.f, 1.f, std::log (f / fc[i]) / std::log (fc[i + 1] / fc[i]));
            disp[b] = tgt[i] + t * (tgt[i + 1] - tgt[i]);
        }
        float mo = 0.f, mt = 0.f; int c = 0;
        for (int b = 0; b < kBands; ++b)
            if (centres[(size_t) b] >= 250.f && centres[(size_t) b] <= 3150.f)
            { mo += outDb[(size_t) b]; mt += disp[b]; ++c; }
        const float off = c > 0 ? (mo - mt) / (float) c : 0.f;
        for (int b = 0; b < kBands; ++b)
        {
            const float x = fx (centres[(size_t) b]), y = dy (disp[b] + off);
            if (b == 0) tgtPath.startNewSubPath (x, y); else tgtPath.lineTo (x, y);
        }
        juce::Path dashed;
        const float dashes[] = { 5.f, 4.f };
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, tgtPath, dashes, 2);
        g.setColour (kTeal);
        g.fillPath (dashed);
    }

    // output line
    for (int b = 0; b < kBands; ++b)
    {
        const float x = fx (centres[(size_t) b]), y = dy (outDb[(size_t) b]);
        if (b == 0) outPath.startNewSubPath (x, y); else outPath.lineTo (x, y);
    }
    g.setColour (kAmber);
    g.strokePath (outPath, juce::PathStrokeType (1.8f));

    g.setFont (11.f);
    g.setColour (kAmber);  g.drawText ("OUTPUT", (int) plot.getX() + 6, (int) plot.getY() + 2, 60, 14, juce::Justification::left);
    g.setColour (juce::Colour (0xffaab4c8)); g.drawText ("INPUT", (int) plot.getX() + 66, (int) plot.getY() + 2, 50, 14, juce::Justification::left);
    g.setColour (kTeal);   g.drawText ("TARGET CURVE", (int) plot.getX() + 120, (int) plot.getY() + 2, 100, 14, juce::Justification::left);

    // meters
    auto row = [&] (const juce::String& name, const juce::String& val, float y, juce::Colour col)
    {
        g.setColour (juce::Colours::grey);
        g.setFont (11.f);
        g.drawText (name, (int) meters.getX(), (int) y, 90, 14, juce::Justification::left);
        g.setColour (col);
        g.setFont (15.f);
        g.drawText (val, (int) meters.getX() + 60, (int) y - 2, (int) meters.getWidth() - 60, 18, juce::Justification::right);
    };
    auto lufsStr = [] (float v) { return v < -90.f ? juce::String ("-inf") : juce::String (v, 1); };
    const float tl = proc.apvts.getRawParameterValue ("targetlufs")->load();
    float y = meters.getY() + 2;
    row ("TARGET LUFS", juce::String (tl, 1), y, kTeal);                       y += 24;
    row ("MOMENTARY", lufsStr (proc.getMomentary()), y, juce::Colours::white); y += 24;
    row ("SHORT-TERM", lufsStr (proc.getShortTerm()), y, kAmber);              y += 24;
    row ("PEAK dBFS", lufsStr (peakHold), y, peakHold > -0.1f ? juce::Colours::red : juce::Colours::white); y += 30;

    auto bar = [&] (const juce::String& name, float gr)
    {
        g.setColour (juce::Colours::grey);
        g.setFont (11.f);
        g.drawText (name, (int) meters.getX(), (int) y, 70, 14, juce::Justification::left);
        auto b = juce::Rectangle<float> (meters.getX() + 72.f, y + 3.f, meters.getWidth() - 72.f, 8.f);
        g.setColour (juce::Colour (0xff22262e));
        g.fillRoundedRectangle (b, 3.f);
        g.setColour (kAmber);
        g.fillRoundedRectangle (b.withWidth (b.getWidth() * juce::jlimit (0.f, 1.f, gr / 12.f)), 3.f);
        y += 20;
    };
    bar ("BASS GR", proc.getBassGr());
    bar ("COMP GR", proc.getCompGr());
    bar ("LIMIT GR", proc.getLimGr());
}

//==============================================================================
MasterEditor::MasterEditor (MasterProcessor& p) : AudioProcessorEditor (&p), proc (p), spectrum (p)
{
    addAndMakeVisible (spectrum);

    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    targetBox.addItemList ({ "Club", "Radio", "Vocals", "iPad", "Phone", "Computer", "Balanced" }, 1);
    addAndMakeVisible (targetBox);
    targetAtt = std::make_unique<ComboAtt> (proc.apvts, "target", targetBox);

    presetLabel.setText ("Preset", juce::dontSendNotification);
    targetLabel.setText ("Target", juce::dontSendNotification);
    for (auto* l : { &presetLabel, &targetLabel })
    {
        l->setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (l);
    }
    statusLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    statusLabel.setFont (juce::Font (13.0f));
    addAndMakeVisible (statusLabel);

    analyzeBtn.setColour (juce::TextButton::buttonColourId, kAmber);
    analyzeBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::black);
    analyzeBtn.onClick = [this]
    {
        if (proc.getAnalysisState() == 0) proc.startAnalysis();
        else if (proc.getAnalysisState() == 1) proc.finishAnalysisNow();
    };
    addAndMakeVisible (analyzeBtn);

    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (autoBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);
    autoAtt   = std::make_unique<ButtonAtt> (proc.apvts, "autolevel", autoBtn);

    const char* bandName[5] = { "LOW", "LOW-MID", "MID", "HI-MID", "HIGH" };
    for (int i = 0; i < 5; ++i)
    {
        const juce::String b = "e" + juce::String (i + 1);
        addKnob (eF[i], bandName[i], b + "f");
        addKnob (eG[i], "Gain", b + "g");
        if (i >= 1 && i <= 3) addKnob (eQ[i], "Q", b + "q");
    }
    addKnob (ct, "Threshold", "cthr");  addKnob (cr, "Ratio", "cratio");
    addKnob (ca, "Attack", "catk");     addKnob (cl, "Release", "crel");
    addKnob (cm, "Makeup", "cmake");
    addKnob (bf, "Bass Freq", "bassf"); addKnob (bt, "Bass Thr", "basst");
    addKnob (br, "Bass Ratio", "bassr"); addKnob (hpf, "High-Pass", "hpf");
    addKnob (drive, "Drive", "drive");  addKnob (ceil, "Ceiling", "ceil");
    addKnob (lrel, "Release", "lrel");  addKnob (lufs, "Target LUFS", "targetlufs");

    setSize (980, 640);
    startTimerHz (10);
}

void MasterEditor::addKnob (Knob& k, const juce::String& name, const juce::String& id)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, kAmber);
    k.slider.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    k.label.setFont (juce::Font (12.0f));
    k.label.attachToComponent (&k.slider, false);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
}

void MasterEditor::timerCallback()
{
    const int st = proc.getAnalysisState();
    if (st == 1)      analyzeBtn.setButtonText ("LISTENING... tap to finish");
    else if (st == 2) analyzeBtn.setButtonText ("APPLYING...");
    else              analyzeBtn.setButtonText ("ANALYZE & MASTER");
    statusLabel.setText (proc.statusText, juce::dontSendNotification);
    repaint (700, 40, 200, 12);
}

void MasterEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kAmber);
    g.setFont (24.0f);
    g.drawText ("DMX MASTERING", 14, 8, 280, 30, juce::Justification::left);

    // analysis progress
    auto pr = juce::Rectangle<float> (700.f, 44.f, 190.f, 5.f);
    g.setColour (juce::Colour (0xff22262e));
    g.fillRoundedRectangle (pr, 2.f);
    g.setColour (kTeal);
    g.fillRoundedRectangle (pr.withWidth (pr.getWidth() * proc.getAnalysisProgress()), 2.f);

    const int py = 296;
    g.setColour (kPanel);
    g.fillRoundedRectangle (10.f, (float) py, 372.f, 336.f, 8.f);
    g.fillRoundedRectangle (390.f, (float) py, 372.f, 336.f, 8.f);
    g.fillRoundedRectangle (770.f, (float) py, 200.f, 336.f, 8.f);

    g.setColour (juce::Colours::grey);
    g.setFont (12.0f);
    g.drawText ("PARAMETRIC EQ", 20, py + 6, 200, 16, juce::Justification::left);
    g.drawText ("COMPRESSOR", 400, py + 6, 200, 16, juce::Justification::left);
    g.drawText ("BASS CONTROL", 400, py + 124, 200, 16, juce::Justification::left);
    g.drawText ("LIMITER", 780, py + 6, 200, 16, juce::Justification::left);
}

void MasterEditor::resized()
{
    presetLabel.setBounds (300, 12, 50, 26);
    presetBox.setBounds (350, 12, 170, 26);
    targetLabel.setBounds (535, 12, 50, 26);
    targetBox.setBounds (585, 12, 100, 26);
    analyzeBtn.setBounds (700, 10, 190, 30);
    statusLabel.setBounds (14, 40, 680, 20);

    spectrum.setBounds (10, 66, 960, 222);

    const int py = 296;
    for (int i = 0; i < 5; ++i)
    {
        const int x = 18 + i * 72;
        place (eF[i], x, py + 44);
        place (eG[i], x, py + 44 + 90);
        if (i >= 1 && i <= 3) place (eQ[i], x, py + 44 + 180);
    }
    Knob* comp[5] = { &ct, &cr, &ca, &cl, &cm };
    for (int i = 0; i < 5; ++i) place (*comp[i], 398 + i * 72, py + 44);
    Knob* bass[4] = { &bf, &bt, &br, &hpf };
    for (int i = 0; i < 4; ++i) place (*bass[i], 398 + i * 72, py + 160);

    place (drive, 778, py + 44);  place (ceil, 778 + 90, py + 44);
    place (lrel, 778, py + 134);  place (lufs, 778 + 90, py + 134);
    bypassBtn.setBounds (782, py + 232, 180, 26);
    autoBtn.setBounds (782, py + 264, 180, 26);
}
