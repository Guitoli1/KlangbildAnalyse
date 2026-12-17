#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout AnalyseAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tilt", 1 }, "Neigung",
                                                         juce::StringArray { "0 dB/Oktave", "3 dB/Oktave", "4,5 dB/Oktave" }, 2));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fall", 1 }, juce::String (juce::CharPointer_UTF8 ("Tr\xc3\xa4gheit")),
                                                        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                                                        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "view", 1 }, "Anzeige",
                                                         juce::StringArray { "Mitte", "Mitte + Seite", "Links + Rechts" }, 1));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "hold", 1 }, "Spitzen halten", true));
    return l;
}

AnalyseAudioProcessor::AnalyseAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildAnalyse", createLayout())
{
}

bool AnalyseAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void AnalyseAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto* b : { &lowL, &lowR, &lowL2, &lowR2 }) { b->set (sr, 150.0, 0.707, mixdsp::Biquad::lowPass); b->reset(); }
    corrCoef = 1.0 - std::exp (-1.0 / (0.3 * sr));
    rmsCoef  = 1.0 - std::exp (-1.0 / (0.3 * sr));
    sLL = sRR = sLR = lLL = lRR = lLR = msL = msR = 0;
}

void AnalyseAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    if (resetRequested.exchange (false)) { maxL.store (0); maxR.store (0); }
    const float* L = buffer.getReadPointer (0);
    const float* R = outCh > 1 ? buffer.getReadPointer (1) : L;
    float pl = 0, pr = 0;
    for (int i = 0; i < n; ++i)
    {
        const float l = L[i], r = R[i];
        scope.push (l, r);
        pl = juce::jmax (pl, std::abs (l)); pr = juce::jmax (pr, std::abs (r));
        sLL += (l * l - sLL) * corrCoef; sRR += (r * r - sRR) * corrCoef; sLR += (l * r - sLR) * corrCoef;
        const float a = lowL2.process (lowL.process (l)), b = lowR2.process (lowR.process (r));
        lLL += (a * a - lLL) * corrCoef; lRR += (b * b - lRR) * corrCoef; lLR += (a * b - lLR) * corrCoef;
        msL += (l * l - msL) * rmsCoef; msR += (r * r - msR) * rmsCoef;
    }
    peakL.store (juce::jmax (pl, peakL.load())); peakR.store (juce::jmax (pr, peakR.load()));
    maxL.store (juce::jmax (pl, maxL.load()));   maxR.store (juce::jmax (pr, maxR.load()));
    rmsL.store ((float) std::sqrt (msL)); rmsR.store ((float) std::sqrt (msR));
    const double e = 1.0e-24;
    const bool sig = sLL + sRR > 1.0e-8;
    hasSignal.store (sig);
    corr.store (sig ? (float) juce::jlimit (-1.0, 1.0, sLR / std::sqrt (sLL * sRR + e)) : 1.0f);
    corrLow.store (lLL + lRR > 1.0e-9 ? (float) juce::jlimit (-1.0, 1.0, lLR / std::sqrt (lLL * lRR + e)) : 1.0f);
}

void AnalyseAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AnalyseAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
}

juce::AudioProcessorEditor* AnalyseAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new AnalyseAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new AnalyseAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnalyseAudioProcessor(); }
#endif
