#include "PluginProcessor.h"
#include "PluginEditor.h"

MirrorMirrorProcessor::MirrorMirrorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool MirrorMirrorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void MirrorMirrorProcessor::prepareToPlay (double sampleRate, int)
{
    const int channels = juce::jmax (1, getTotalNumInputChannels());
    loudness.prepare (sampleRate, channels);
    truePeak.prepare (sampleRate, channels);

    momentary.store ((float) mm::LoudnessMeter::silence);
    shortTerm.store ((float) mm::LoudnessMeter::silence);
    integrated.store ((float) mm::LoudnessMeter::silence);
    truePeakMax.store (0.0f);
    truePeakRecent.store (0.0f);
}

void MirrorMirrorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numInputs = getTotalNumInputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = numInputs; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (resetRequested.exchange (false))
    {
        loudness.resetIntegrated();
        truePeak.reset();
        truePeakMax.store (0.0f);
    }

    const int channels = juce::jmin (numInputs, buffer.getNumChannels());
    if (channels <= 0 || numSamples <= 0)
        return;

    // Audio is not modified: we only read it.
    const float* const* data = buffer.getArrayOfReadPointers();
    loudness.process (data, channels, numSamples);
    const float blockPeak = truePeak.process (data, channels, numSamples);

    momentary.store ((float) loudness.getMomentaryLufs());
    shortTerm.store ((float) loudness.getShortTermLufs());
    integrated.store ((float) loudness.getIntegratedLufs());
    truePeakMax.store (truePeak.getMaxTruePeak());

    // Lock-free "max" so the UI never misses a short peak between two repaints.
    float previous = truePeakRecent.load();
    while (blockPeak > previous && ! truePeakRecent.compare_exchange_weak (previous, blockPeak)) {}
}

MirrorMirrorProcessor::Readings MirrorMirrorProcessor::takeReadings()
{
    return { momentary.load(),
             shortTerm.load(),
             integrated.load(),
             (float) mm::TruePeakMeter::linearToDb (truePeakMax.load()),
             (float) mm::TruePeakMeter::linearToDb (truePeakRecent.exchange (0.0f)) };
}

juce::AudioProcessorEditor* MirrorMirrorProcessor::createEditor()
{
    return new MirrorMirrorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MirrorMirrorProcessor();
}
