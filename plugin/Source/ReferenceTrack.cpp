#include "ReferenceTrack.h"

#include "mm/Features.h"
#include "mm/LoudnessMeter.h"
#include "mm/Resampler.h"
#include "mm/TruePeakMeter.h"

bool ReferenceTrack::isSupportedFile (const juce::File& f)
{
    return f.existsAsFile() && f.hasFileExtension ("wav;wave;aif;aiff;mp3;flac");
}

std::unique_ptr<ReferenceTrack> ReferenceTrack::load (const juce::File& file, double sampleRate, juce::String& error)
{
    if (! isSupportedFile (file))
    {
        error = "Unsupported file type";
        return nullptr;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
    {
        error = "Could not read this file";
        return nullptr;
    }

    if ((double) reader->lengthInSamples / reader->sampleRate > maxMinutes * 60.0)
    {
        error = "File is longer than " + juce::String ((int) maxMinutes) + " minutes";
        return nullptr;
    }

    const int length = (int) reader->lengthInSamples;
    const int fileChannels = (int) juce::jmax (1u, reader->numChannels);

    juce::AudioBuffer<float> decoded (juce::jmin (2, fileChannels), length);
    if (! reader->read (&decoded, 0, length, 0, true, decoded.getNumChannels() > 1))
    {
        error = "Could not decode this file";
        return nullptr;
    }

    auto track = std::make_unique<ReferenceTrack>();
    track->file = file;
    track->name = file.getFileNameWithoutExtension();
    track->sampleRate = sampleRate;

    // Convert to the session rate; mono files play on both sides.
    std::vector<float> left = mm::resample (decoded.getReadPointer (0), (size_t) length, reader->sampleRate, sampleRate);
    std::vector<float> right = decoded.getNumChannels() > 1
                                   ? mm::resample (decoded.getReadPointer (1), (size_t) length, reader->sampleRate, sampleRate)
                                   : left;

    const int outLength = (int) juce::jmin (left.size(), right.size());
    if (outLength <= 0)
    {
        error = "File is empty";
        return nullptr;
    }

    track->audio.setSize (2, outLength);
    track->audio.copyFrom (0, 0, left.data(), outLength);
    track->audio.copyFrom (1, 0, right.data(), outLength);

    // Measure the whole song once: loudness for matching, true peak for later comparisons.
    // Mono sources are measured as one channel (BS.1770 sums channels, so a duplicated
    // mono signal would read 3 dB louder than the file really is).
    {
        const int measureChannels = decoded.getNumChannels() > 1 ? 2 : 1;
        mm::LoudnessMeter loudness;
        mm::TruePeakMeter truePeak;
        loudness.prepare (sampleRate, measureChannels);
        truePeak.prepare (sampleRate, measureChannels);

        const float* channels[] = { track->audio.getReadPointer (0), track->audio.getReadPointer (1) };
        constexpr int block = 4096;
        for (int pos = 0; pos < outLength; pos += block)
        {
            const int n = juce::jmin (block, outLength - pos);
            const float* ptrs[] = { channels[0] + pos, channels[1] + pos };
            loudness.process (ptrs, measureChannels, n);
            truePeak.process (ptrs, measureChannels, n);
        }

        track->integratedLufs = loudness.getIntegratedLufs();

        // 100 ms measurement blocks over the whole song (tonal balance, width, peaks).
        mm::FeatureExtractor fx;
        fx.prepare (sampleRate);
        track->featureBlockLength = juce::jmax (1, (int) std::lround (sampleRate * 0.1));
        track->features.reserve ((size_t) (outLength / track->featureBlockLength + 2));
        mm::FeatureBlock out[4];
        for (int pos = 0; pos < outLength; pos += block)
        {
            const int n = juce::jmin (block, outLength - pos);
            const float* ptrs[] = { channels[0] + pos, channels[1] + pos };
            const int made = fx.process (ptrs, measureChannels, n, out, 4);
            track->features.insert (track->features.end(), out, out + made);
        }
        track->truePeakDb = (float) mm::TruePeakMeter::linearToDb (truePeak.getMaxTruePeak());
    }

    // Waveform overview.
    track->overview.assign (overviewPoints, 0.0f);
    for (int p = 0; p < overviewPoints; ++p)
    {
        const int start = (int) ((int64_t) outLength * p / overviewPoints);
        const int end = (int) ((int64_t) outLength * (p + 1) / overviewPoints);
        float peak = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            peak = juce::jmax (peak, track->audio.getMagnitude (ch, start, juce::jmax (1, end - start)));
        track->overview[(size_t) p] = juce::jmin (1.0f, peak);
    }

    return track;
}
