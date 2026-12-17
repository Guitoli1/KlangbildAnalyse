#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "MixDsp.h"

// Klangbild Analyse: Spektrum, Stereobild (Goniometer + Korrelation) und Pegel – das Signal bleibt unverändert.
class AnalyseAudioProcessor : public juce::AudioProcessor
{
public:
    AnalyseAudioProcessor();
    ~AnalyseAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Klangbild Analyse"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Ringpuffer für Spektrum und Goniometer (schreibt der Audio-Thread, liest die Oberfläche)
    struct Scope
    {
        static constexpr int size = 1 << 15, mask = size - 1;
        std::array<float, size> l {}, r {};
        std::atomic<int> wpos { 0 };
        void push (float a, float b) { const int p = wpos.load (std::memory_order_relaxed); l[(size_t) p] = a; r[(size_t) p] = b; wpos.store ((p + 1) & mask, std::memory_order_release); }
        void copyLatest (int n, float* outL, float* outR) const
        {
            const int end = wpos.load (std::memory_order_acquire);
            for (int i = 0; i < n; ++i) { const int k = (end - n + i) & mask; outL[i] = l[(size_t) k]; outR[i] = r[(size_t) k]; }
        }
    } scope;

    // Pegel (linear) und Korrelation
    std::atomic<float> peakL { 0 }, peakR { 0 };       // seit der letzten Abfrage (Oberfläche setzt zurück)
    std::atomic<float> rmsL { 0 }, rmsR { 0 };         // 300 ms
    std::atomic<float> maxL { 0 }, maxR { 0 };         // seit „Zurücksetzen“
    std::atomic<float> corr { 1 }, corrLow { 1 };      // −1 … +1
    std::atomic<bool> hasSignal { false };
    void resetMax() { resetRequested.store (true); }
    double getSampleRateSafe() const { return sr; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    mixdsp::Biquad lowL, lowR, lowL2, lowR2;
    double sLL = 0, sRR = 0, sLR = 0, lLL = 0, lRR = 0, lLR = 0, msL = 0, msR = 0;
    double corrCoef = 0.001, rmsCoef = 0.001;
    std::atomic<bool> resetRequested { false };
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalyseAudioProcessor)
};
