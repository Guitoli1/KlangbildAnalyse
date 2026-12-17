#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "VintageUI.h"
#include "RackStyle.h"

class AnalyseAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AnalyseAudioProcessorEditor (AnalyseAudioProcessor&);
    ~AnalyseAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Spektrum: FFT 8192, 1/6-Oktav-geglättet, mit Neigung und Spitzenlinie
    struct SpectrumView : public juce::Component
    {
        explicit SpectrumView (AnalyseAudioProcessor& p) : proc (p) {}
        AnalyseAudioProcessor& proc;
        static constexpr int fftOrder = 13, fftSize = 1 << fftOrder, cols = 360;
        juce::dsp::FFT fft { fftOrder };
        juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
        std::vector<float> bufL = std::vector<float> (fftSize), bufR = std::vector<float> (fftSize), work = std::vector<float> (fftSize * 2);
        std::array<std::array<float, cols>, 2> shown {}, peak {};
        bool initialised = false;
        void update (float dt);
        void analyse (const std::vector<float>& sig, std::array<float, cols>& out);
        float freqOfCol (int c) const { return 20.0f * std::pow (1000.0f, (float) c / (float) (cols - 1)); }
        void paint (juce::Graphics&) override;
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (10.0f, 8.0f).withTrimmedLeft (28.0f).withTrimmedBottom (16.0f).withTrimmedTop (14.0f); }
    };
    // Goniometer und Korrelationsgradmesser
    struct StereoView : public juce::Component
    {
        explicit StereoView (AnalyseAudioProcessor& p) : proc (p) {}
        AnalyseAudioProcessor& proc;
        std::vector<float> l = std::vector<float> (2048), r = std::vector<float> (2048);
        float agc = 1.0f, corr = 1.0f, corrLow = 1.0f;
        void update();
        void paint (juce::Graphics&) override;
    };
    // Pegelanzeige L/R: Spitze und RMS, Zahlen
    struct MeterView : public juce::Component
    {
        explicit MeterView (AnalyseAudioProcessor& p) : proc (p) {}
        AnalyseAudioProcessor& proc;
        std::array<float, 2> pk { -100, -100 }, rms { -100, -100 }, hold { -100, -100 };
        void update (float dt);
        void paint (juce::Graphics&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, const juce::String& steps = {});
    void timerCallback() override;
    void renderPanel();

    AnalyseAudioProcessor& proc;
    RackLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ToggleButton holdSwitch;
    std::unique_ptr<ButtonAttachment> holdAttachment;
    juce::TextButton resetButton;
    SpectrumView spectrum { proc };
    StereoView stereo { proc };
    MeterView meters { proc };

    static constexpr int rackW = 1400, rackH = 720;
    juce::Rectangle<int> nameplate, tagArea, holdLabel;
    std::array<juce::Rectangle<int>, 4> sections;
    std::array<juce::Rectangle<int>, 3> bezels;
    juce::Image panelImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalyseAudioProcessorEditor)
};
