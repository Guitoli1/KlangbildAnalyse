#include "PluginEditor.h"

using namespace vintage;

namespace
{
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
const juce::Colour amber { 0xffe7b45a }, sky { 0xff8cc4ec }, green { 0xff9ed58a }, redish { 0xffe88a8a }, screenBg { 0xff0e1012 };
juce::String num (float v, int d = 1) { return juce::String (v, d).replaceCharacter ('.', ','); }
juce::String dbStr (float db) { return db <= -99.0f ? u8 ("\xe2\x88\x92\xe2\x88\x9e") : (db < 0 ? u8 ("\xe2\x88\x92") : juce::String()) + num (std::abs (db)); }
}

AnalyseAudioProcessorEditor::AnalyseAudioProcessorEditor (AnalyseAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    addKnob ("tilt", "NEIGUNG (DB/OKT.)", "0|3|4,5");
    addKnob ("fall", u8 ("TR\xc3\x84GHEIT"), "SCHNELL||||LANGSAM");
    addKnob ("view", "ANZEIGE", u8 ("M|M+S|L+R"));
    for (int i : { 0, 2 }) knobs[(size_t) i]->slider.setMouseDragSensitivity (120);

    holdSwitch.setButtonText ("x");
    holdSwitch.getProperties().set ("onText", "AN");
    holdSwitch.getProperties().set ("offText", "AUS");
    holdSwitch.getProperties().set ("lamp", (int) lampAmber.getARGB());
    rack::styleToggle (holdSwitch);
    addAndMakeVisible (holdSwitch);
    holdAttachment = std::make_unique<ButtonAttachment> (proc.apvts, "hold", holdSwitch);
    resetButton.setButtonText (u8 ("SPITZEN ZUR\xc3\x9c" "CKSETZEN"));
    resetButton.onClick = [this]
    {
        proc.resetMax();
        for (auto& pk : spectrum.peak) pk.fill (-120.0f);
        meters.hold = { -100, -100 };
    };
    addAndMakeVisible (resetButton);

    for (auto* c : std::initializer_list<juce::Component*> { &spectrum, &stereo, &meters })
    {
        c->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (c);
    }
    setSize (rackW, rackH);
    startTimerHz (30);
}

AnalyseAudioProcessorEditor::~AnalyseAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

AnalyseAudioProcessorEditor::Knob& AnalyseAudioProcessorEditor::addKnob (const juce::String& paramID, const juce::String& name, const juce::String& steps)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k->slider.setMouseDragSensitivity (220);
    if (steps.isNotEmpty())
        k->slider.getProperties().set ("stepLabels", steps);
    addAndMakeVisible (k->slider);
    k->attachment = std::make_unique<SliderAttachment> (proc.apvts, paramID, k->slider);
    if (auto* rp = proc.apvts.getParameter (paramID))
    {
        k->slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
        k->slider.setTooltip (rp->getName (64));
    }
    knobs.push_back (std::move (k));
    return *knobs.back();
}

void AnalyseAudioProcessorEditor::timerCallback()
{
    constexpr float dt = 1.0f / 30.0f;
    spectrum.update (dt);
    stereo.update();
    meters.update (dt);
    spectrum.repaint(); stereo.repaint(); meters.repaint();
}

//==============================================================================
void AnalyseAudioProcessorEditor::SpectrumView::analyse (const std::vector<float>& sig, std::array<float, cols>& out)
{
    std::fill (work.begin(), work.end(), 0.0f);
    std::copy (sig.begin(), sig.end(), work.begin());
    window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (work.data());
    const double sr = proc.getSampleRateSafe();
    const float norm = 4.0f / (float) fftSize;   // Sinus mit Amplitude 1 → 0 dB
    const int tilt = juce::roundToInt (proc.apvts.getRawParameterValue ("tilt")->load());
    const float slope = tilt == 0 ? 0.0f : (tilt == 1 ? 3.0f : 4.5f);
    for (int c = 0; c < cols; ++c)
    {
        const float f = freqOfCol (c);
        const float f0 = f * 0.9439f, f1 = f * 1.0595f;   // ±1/12 Oktave = 1/6-Oktav-Band
        int b0 = (int) std::floor (f0 / sr * fftSize), b1 = (int) std::ceil (f1 / sr * fftSize);
        b0 = juce::jlimit (1, fftSize / 2 - 1, b0); b1 = juce::jlimit (b0, fftSize / 2 - 1, b1);
        float mx = 0.0f;
        for (int b = b0; b <= b1; ++b) mx = juce::jmax (mx, work[(size_t) b]);
        out[(size_t) c] = juce::Decibels::gainToDecibels (mx * norm, -120.0f) + slope * std::log2 (f / 1000.0f);
    }
}

void AnalyseAudioProcessorEditor::SpectrumView::update (float dt)
{
    proc.scope.copyLatest (fftSize, bufL.data(), bufR.data());
    const int view = juce::roundToInt (proc.apvts.getRawParameterValue ("view")->load());
    std::vector<float> a ((size_t) fftSize), b ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        if (view == 2) { a[(size_t) i] = bufL[(size_t) i]; b[(size_t) i] = bufR[(size_t) i]; }
        else           { a[(size_t) i] = 0.5f * (bufL[(size_t) i] + bufR[(size_t) i]); b[(size_t) i] = 0.5f * (bufL[(size_t) i] - bufR[(size_t) i]); }
    }
    std::array<std::array<float, cols>, 2> now {};
    analyse (a, now[0]);
    analyse (b, now[1]);
    const float fall = 6.0f + (1.0f - proc.apvts.getRawParameterValue ("fall")->load() * 0.01f) * 54.0f;   // dB pro Sekunde
    const bool hold = proc.apvts.getRawParameterValue ("hold")->load() > 0.5f;
    for (int k = 0; k < 2; ++k)
        for (int c = 0; c < cols; ++c)
        {
            float& s = shown[(size_t) k][(size_t) c];
            const float v = now[(size_t) k][(size_t) c];
            if (! initialised) s = -120.0f;
            s = v > s ? v : juce::jmax (v, s - fall * dt);
            float& pk = peak[(size_t) k][(size_t) c];
            if (! initialised) pk = -120.0f;
            pk = hold ? juce::jmax (pk, s) : juce::jmax (s, pk - 12.0f * dt);
        }
    initialised = true;
}

void AnalyseAudioProcessorEditor::SpectrumView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screenBg);
    g.fillRoundedRectangle (b, 4.0f);
    const auto pl = plot();
    constexpr float top = 0.0f, range = 90.0f;
    auto yOf = [pl] (float db) { return pl.getY() + juce::jlimit (0.0f, 1.0f, (top - db) / range) * pl.getHeight(); };
    auto xOfF = [pl] (float f) { return pl.getX() + std::log (f / 20.0f) / std::log (1000.0f) * pl.getWidth(); };

    g.setFont (juce::FontOptions (10.0f));
    for (int d = 0; d >= -90; d -= 15)
    {
        const float y = yOf ((float) d);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) y, pl.getX(), pl.getRight());
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText (juce::String (d), juce::Rectangle<float> (b.getX() + 2.0f, y - 6.0f, 34.0f, 12.0f), juce::Justification::centredLeft);
    }
    const std::pair<float, const char*> marks[] = { { 30, "30" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" },
                                                    { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
    for (auto [f, t] : marks)
    {
        const float x = xOfF (f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) x, pl.getY(), pl.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText (t, juce::Rectangle<float> (x - 20.0f, pl.getBottom() + 2.0f, 40.0f, 12.0f), juce::Justification::centred);
    }
    // Frequenzbereiche als Hilfe
    const std::tuple<float, float, juce::String> zones[] = { { 20.0f, 60.0f, "SUB" }, { 60.0f, 250.0f, "BASS" }, { 250.0f, 2000.0f, "MITTEN" },
                                                             { 2000.0f, 6000.0f, u8 ("PR\xc3\x84SENZ") }, { 6000.0f, 20000.0f, "BRILLANZ" } };
    g.setFont (juce::FontOptions (9.5f).withStyle ("Bold"));
    for (auto& [f0, f1, name] : zones)
    {
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawText (name, juce::Rectangle<float> (xOfF (f0), pl.getY() - 13.0f, xOfF (f1) - xOfF (f0), 12.0f), juce::Justification::centred);
    }

    const int view = juce::roundToInt (proc.apvts.getRawParameterValue ("view")->load());
    auto pathOf = [&] (const std::array<float, cols>& v, bool closed)
    {
        juce::Path p;
        for (int c = 0; c < cols; ++c)
        {
            const float x = pl.getX() + (float) c / (float) (cols - 1) * pl.getWidth(), y = yOf (v[(size_t) c]);
            if (c == 0) { if (closed) { p.startNewSubPath (x, pl.getBottom()); p.lineTo (x, y); } else p.startNewSubPath (x, y); }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (pl.getRight(), pl.getBottom()); p.closeSubPath(); }
        return p;
    };
    const juce::Colour c0 = view == 2 ? sky : amber, c1 = view == 2 ? redish : sky;
    auto main = pathOf (shown[0], true);
    g.setGradientFill (juce::ColourGradient (c0.withAlpha (0.55f), 0, pl.getY(), c0.withAlpha (0.12f), 0, pl.getBottom(), false));
    g.fillPath (main);
    g.setColour (c0);
    g.strokePath (pathOf (shown[0], false), juce::PathStrokeType (1.5f));
    if (view >= 1)
    {
        g.setColour (c1.withAlpha (0.9f));
        g.strokePath (pathOf (shown[1], false), juce::PathStrokeType (1.3f));
    }
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.strokePath (pathOf (peak[0], false), juce::PathStrokeType (0.9f));

    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    const auto leg = pl.withHeight (14.0f).translated (6.0f, 4.0f);
    g.setColour (c0); g.drawText (view == 2 ? "LINKS" : "MITTE", leg, juce::Justification::topLeft);
    if (view >= 1) { g.setColour (c1); g.drawText (view == 2 ? "RECHTS" : "SEITE", leg.withTrimmedLeft (60.0f), juce::Justification::topLeft); }
    g.setColour (juce::Colours::white.withAlpha (0.55f)); g.drawText ("SPITZE", leg.withTrimmedLeft (130.0f), juce::Justification::topLeft);
}

//==============================================================================
void AnalyseAudioProcessorEditor::StereoView::update()
{
    proc.scope.copyLatest ((int) l.size(), l.data(), r.data());
    float mx = 1.0e-4f;
    for (size_t i = 0; i < l.size(); ++i) mx = juce::jmax (mx, std::abs (l[i]), std::abs (r[i]));
    const float want = juce::jlimit (1.0f, 60.0f, 0.7f / mx);   // automatische Verstärkung, damit man auch leise Signale sieht
    agc += (want - agc) * (want < agc ? 0.5f : 0.08f);
    corr += (proc.corr.load() - corr) * 0.3f;
    corrLow += (proc.corrLow.load() - corrLow) * 0.3f;
}

void AnalyseAudioProcessorEditor::StereoView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screenBg);
    g.fillRoundedRectangle (b, 4.0f);
    const float side = juce::jmin (b.getWidth() - 20.0f, b.getHeight() - 96.0f);
    const auto gon = juce::Rectangle<float> (side, side).withCentre ({ b.getCentreX(), b.getY() + 10.0f + side * 0.5f });
    const auto c = gon.getCentre();
    const float R = side * 0.5f;
    // Raute (45° gedreht) mit Achsen L, R, M, S
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    juce::Path dia; dia.addTriangle (c.x, c.y - R, c.x + R, c.y, c.x, c.y + R); dia.addTriangle (c.x, c.y - R, c.x - R, c.y, c.x, c.y + R);
    g.strokePath (dia, juce::PathStrokeType (1.0f));
    g.drawLine (c.x, c.y - R, c.x, c.y + R, 1.0f);
    g.drawLine (c.x - R, c.y, c.x + R, c.y, 1.0f);
    g.drawLine (c.x - R * 0.707f, c.y - R * 0.707f, c.x + R * 0.707f, c.y + R * 0.707f, 0.8f);
    g.drawLine (c.x + R * 0.707f, c.y - R * 0.707f, c.x - R * 0.707f, c.y + R * 0.707f, 0.8f);
    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.drawText ("M", juce::Rectangle<float> (c.x - 8.0f, gon.getY() - 2.0f, 16.0f, 12.0f), juce::Justification::centred);
    g.drawText ("L", juce::Rectangle<float> (c.x - R * 0.72f - 14.0f, c.y - R * 0.72f - 12.0f, 12.0f, 12.0f), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (c.x + R * 0.72f + 2.0f, c.y - R * 0.72f - 12.0f, 12.0f, 12.0f), juce::Justification::centred);
    g.drawText ("+S", juce::Rectangle<float> (gon.getX() - 2.0f, c.y - 14.0f, 20.0f, 12.0f), juce::Justification::centredLeft);
    g.drawText (u8 ("\xe2\x88\x92S"), juce::Rectangle<float> (gon.getRight() - 18.0f, c.y - 14.0f, 20.0f, 12.0f), juce::Justification::centredRight);
    // Punkte
    g.setColour (green.withAlpha (0.55f));
    for (size_t i = 0; i < l.size(); ++i)
    {
        const float m = (l[i] + r[i]) * 0.7071f * agc, s = (l[i] - r[i]) * 0.7071f * agc;
        const float x = c.x - s * R, y = c.y - m * R;
        if (gon.expanded (4.0f).contains (x, y)) g.fillRect (x, y, 1.6f, 1.6f);
    }
    // Korrelation
    auto bar = [&] (juce::Rectangle<float> r, float v, const juce::String& label)
    {
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
        g.drawText (label, r.withHeight (12.0f), juce::Justification::centredLeft);
        g.drawText ((v >= 0 ? "+" : u8 ("\xe2\x88\x92")) + num (std::abs (v), 2), r.withHeight (12.0f), juce::Justification::centredRight);
        const auto t = r.withTrimmedTop (15.0f).withHeight (12.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (t, 2.0f);
        const float x0 = t.getCentreX(), x1 = t.getX() + (v + 1.0f) * 0.5f * t.getWidth();
        g.setColour (v < 0.0f ? redish : (v < 0.3f ? amber : green));
        g.fillRect (juce::Rectangle<float> (juce::jmin (x0, x1), t.getY() + 2.0f, std::abs (x1 - x0), t.getHeight() - 4.0f));
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawVerticalLine ((int) x0, t.getY(), t.getBottom());
        g.setFont (juce::FontOptions (9.0f));
        g.drawText (u8 ("\xe2\x88\x92" "1"), t.translated (0.0f, 13.0f), juce::Justification::centredLeft);
        g.drawText ("0", t.translated (0.0f, 13.0f), juce::Justification::centred);
        g.drawText ("+1", t.translated (0.0f, 13.0f), juce::Justification::centredRight);
    };
    const auto area = b.reduced (14.0f, 0.0f).withTop (gon.getBottom() + 12.0f);
    bar (area.withHeight (40.0f), corr, "KORRELATION");
    bar (area.withTrimmedTop (44.0f).withHeight (40.0f), corrLow, u8 ("TIEFEN < 150 HZ (MONO-TAUGLICH?)"));
}

//==============================================================================
void AnalyseAudioProcessorEditor::MeterView::update (float dt)
{
    const float pl = proc.peakL.exchange (0.0f), pr = proc.peakR.exchange (0.0f);
    const float in[2] = { pl, pr }, rm[2] = { proc.rmsL.load(), proc.rmsR.load() };
    for (int c = 0; c < 2; ++c)
    {
        const float pdb = juce::Decibels::gainToDecibels (in[c], -100.0f);
        pk[(size_t) c] = pdb > pk[(size_t) c] ? pdb : pk[(size_t) c] - 24.0f * dt;
        rms[(size_t) c] = juce::Decibels::gainToDecibels (rm[c], -100.0f);
    }
    hold = { juce::Decibels::gainToDecibels (proc.maxL.load(), -100.0f), juce::Decibels::gainToDecibels (proc.maxR.load(), -100.0f) };
}

void AnalyseAudioProcessorEditor::MeterView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screenBg);
    g.fillRoundedRectangle (b, 4.0f);
    const auto area = b.reduced (14.0f, 10.0f);
    const auto barsArea = area.withWidth (area.getWidth() * 0.62f);
    const auto textArea = area.withTrimmedLeft (barsArea.getWidth() + 18.0f);
    auto xOf = [barsArea] (float db) { return barsArea.getX() + 18.0f + juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * (barsArea.getWidth() - 18.0f); };
    const char* names[] = { "L", "R" };
    for (int c = 0; c < 2; ++c)
    {
        const auto row = juce::Rectangle<float> (barsArea.getX(), barsArea.getY() + 8.0f + (float) c * 40.0f, barsArea.getWidth(), 26.0f);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (juce::FontOptions (12.0f).withStyle ("Bold"));
        g.drawText (names[c], row.withWidth (16.0f), juce::Justification::centredLeft);
        const auto t = row.withTrimmedLeft (18.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (t, 2.0f);
        const float xr = xOf (rms[(size_t) c]), xp = xOf (pk[(size_t) c]);
        g.setGradientFill (juce::ColourGradient (green, t.getX(), 0, redish, t.getRight(), 0, false));
        g.fillRect (juce::Rectangle<float> (t.getX(), t.getY() + 3.0f, xr - t.getX(), t.getHeight() - 6.0f));
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (xr, t.getY() + 9.0f, juce::jmax (0.0f, xp - xr), t.getHeight() - 18.0f));
        g.setColour (pk[(size_t) c] > -0.1f ? redish : juce::Colours::white);
        g.fillRect (xp - 1.0f, t.getY() + 2.0f, 2.0f, t.getHeight() - 4.0f);
        const float xh = xOf (hold[(size_t) c]);
        g.setColour (amber);
        g.fillRect (xh - 1.0f, t.getY(), 2.0f, t.getHeight());
    }
    g.setFont (juce::FontOptions (9.5f));
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    for (int d = -60; d <= 0; d += 6)
        g.drawText (juce::String (d), juce::Rectangle<float> (xOf ((float) d) - 14.0f, barsArea.getY() + 88.0f, 28.0f, 12.0f), juce::Justification::centred);
    g.drawText (u8 ("BALKEN = RMS \xc2\xb7 STRICH = SPITZE \xc2\xb7 GOLD = H\xc3\x96" "CHSTWERT"), juce::Rectangle<float> (barsArea.getX() + 18.0f, barsArea.getY() + 104.0f, barsArea.getWidth(), 12.0f), juce::Justification::centredLeft);

    // Zahlen
    const float hmax = juce::jmax (hold[0], hold[1]), rmsAvg = juce::Decibels::gainToDecibels (0.5f * (juce::Decibels::decibelsToGain (rms[0]) + juce::Decibels::decibelsToGain (rms[1])), -100.0f);
    const float crest = hmax > -99.0f && rmsAvg > -99.0f ? juce::jmax (pk[0], pk[1]) - rmsAvg : 0.0f;
    const float bal = rms[0] > -99.0f && rms[1] > -99.0f ? rms[1] - rms[0] : 0.0f;
    const std::pair<juce::String, juce::String> rows[] = {
        { u8 ("H\xc3\x96" "CHSTWERT"), dbStr (hmax) + " dBFS" },
        { "RMS", dbStr (rmsAvg) + " dBFS" },
        { "CREST-FAKTOR", num (juce::jmax (0.0f, crest)) + " dB" },
        { "BALANCE", std::abs (bal) < 0.25f ? juce::String ("MITTE") : (num (std::abs (bal)) + " dB " + (bal > 0 ? "RECHTS" : "LINKS")) } };
    for (int i = 0; i < 4; ++i)
    {
        const auto r = juce::Rectangle<float> (textArea.getX(), textArea.getY() + 4.0f + (float) i * 28.0f, textArea.getWidth(), 24.0f);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
        g.drawText (rows[i].first, r, juce::Justification::centredLeft);
        g.setColour (i == 0 && hmax > -0.1f ? redish : rack::silk);
        g.setFont (juce::FontOptions (15.0f).withStyle ("Bold"));
        g.drawText (rows[i].second, r, juce::Justification::centredRight);
    }
}

//==============================================================================
void AnalyseAudioProcessorEditor::renderPanel()
{
    panelImage = rack::renderPanel (rackW, rackH, 47);
    juce::Graphics g (panelImage);
    const char* titles[] = { "SPEKTRUM \xc2\xb7 1/6 OKTAVE", "STEREOBILD", "PEGEL", "ANZEIGE" };
    for (size_t i = 0; i < sections.size(); ++i)
        rack::drawSection (g, sections[i], u8 (titles[i]), lnf);
    for (auto& bz : bezels)
        rack::drawBezel (g, bz, 8.0f);
    for (auto& k : knobs)
        rack::drawKnobLabel (g, k->slider, k->name, lnf, 11.0f);
    rack::drawLabel (g, "SPITZEN HALTEN", holdLabel.toFloat(), lnf, 11.0f, juce::Justification::centredLeft);
    rack::drawNameplate (g, nameplate, "ANALYSE", rack::u8 ("SPEKTRUM \xc2\xb7 STEREO \xc2\xb7 PEGEL"), lnf);
    // kleine Lesehilfe
    const char* tips[] = { "SO LIEST DU ES", "KORRELATION +1 = MONO", "UM 0 = SEHR BREIT", "UNTER 0 = PHASENPROBLEM,", "  IN MONO FEHLT ETWAS", "TIEFEN SOLLTEN NAHE +1 SEIN",
                           "4,5 DB/OKT. NEIGUNG: EIN", "  AUSGEWOGENER MIX WIRKT FLACH" };
    for (int i = 0; i < 8; ++i)
        rack::drawLabel (g, u8 (tips[i]), juce::Rectangle<float> ((float) holdLabel.getX(), (float) holdLabel.getY() + 140.0f + (float) i * 20.0f + (i > 0 ? 8.0f : 0.0f), (float) holdLabel.getWidth() + 10.0f, 14.0f),
                         lnf, i == 0 ? 11.0f : 9.5f, juce::Justification::centredLeft);
    rack::drawTypeTag (g, rack::u8 ("TYP KB-95  \xc2\xb7  NR. 1401"), tagArea, lnf);
}

void AnalyseAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (panelImage, 0, 0);
}

void AnalyseAudioProcessorEditor::resized()
{
    const int top = 30, bottom = rackH - 34;
    const int topH = 450;
    sections[0] = { 72, top, 760, topH };
    sections[1] = { 844, top, 306, topH };
    const int ry = top + topH + 18, rh = bottom - ry;
    sections[2] = { 72, ry, 680, rh };
    sections[3] = { 764, ry, 386, rh };

    bezels[0] = sections[0].reduced (14).withTrimmedTop (20);
    bezels[1] = sections[1].reduced (14).withTrimmedTop (20);
    bezels[2] = sections[2].reduced (14).withTrimmedTop (20);
    spectrum.setBounds (bezels[0].reduced (8));
    stereo.setBounds (bezels[1].reduced (8));
    meters.setBounds (bezels[2].reduced (8));

    const int ky = ry + 30 + 62;
    for (int k = 0; k < 3; ++k)
        knobs[(size_t) k]->slider.setBounds (juce::Rectangle<int> (104, 104).withCentre ({ sections[3].getX() + 70 + k * 123, ky }));

    const int colX = 1166, colW = rackW - 56 - 16 - colX;
    nameplate = { colX, top - 8, colW, 88 };
    holdLabel = { colX + 4, top + 112, colW, 14 };
    holdSwitch.setBounds (colX + 4, top + 130, 150, 40);
    resetButton.setBounds (colX, top + 190, colW, 32);
    tagArea = { colX - 60, rackH - 28, colW + 60, 16 };
    renderPanel();
}
