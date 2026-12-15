#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "mm/LoudnessMatch.h"

namespace
{
    constexpr double switchFadeMs = 30.0;     // A/B crossfade
    constexpr double matchGlideMs = 250.0;    // loudness-match gain changes
    constexpr double transportFadeMs = 20.0;  // reference fades when the DAW starts/stops

    // Pre-master alignment: how much audio is compared, and the largest chain delay searched.
    constexpr int alignWindow = 24576;
    constexpr int alignMaxLag = 8192;

    constexpr double loopFadeMs = 5.0;        // tiny fade at loop edges so the jump never clicks
    constexpr size_t maxHistoryBlocks = 6000; // 10 minutes of 100 ms blocks

    float dbToGain (double db) { return (float) std::pow (10.0, db / 20.0); }
}

//==============================================================================
/** Measures the delay between the pre-master and the master in the background. */
class MirrorMirrorProcessor::AlignThread : public juce::Thread
{
public:
    explicit AlignThread (MirrorMirrorProcessor& p)
        : Thread ("Mirror Mirror align"), owner (p)
    {
        pre.resize ((size_t) alignWindow);
        post.resize ((size_t) alignWindow);
    }

    void run() override
    {
        uint64_t lastAnalysed = 0;

        while (! threadShouldExit())
        {
            wait (owner.premasterAligned.load() ? 5000 : 1000);
            if (threadShouldExit())
                break;

            if (owner.linkChangedForAlign.exchange (false))
            {
                tracker.reset();
                owner.premasterAligned.store (false);
            }

            if (owner.linkedSlot.load() == nullptr || owner.alignRing.getCapacity() < 2 * alignWindow)
                continue;

            const uint64_t written = owner.alignRing.getWritten();
            if (written < (uint64_t) alignWindow || written - lastAnalysed < (uint64_t) alignWindow / 2)
                continue;

            float* dest[] = { pre.data(), post.data() };
            if (! owner.alignRing.read (dest, 2, written - (uint64_t) alignWindow, alignWindow))
                continue;

            lastAnalysed = written;

            if (tracker.update (mm::estimateDelay (pre.data(), post.data(), alignWindow, alignMaxLag)))
            {
                owner.premasterDelay.store (tracker.getDelay());
                owner.premasterAligned.store (true);
            }
        }
    }

private:
    MirrorMirrorProcessor& owner;
    std::vector<float> pre, post;
    mm::DelayTracker tracker;
};

//==============================================================================
MirrorMirrorProcessor::MirrorMirrorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    alignRing.prepare (2, 4 * alignWindow);
    alignThread = std::make_unique<AlignThread> (*this);
    alignThread->startThread (juce::Thread::Priority::low);
    startTimerHz (15);
}

MirrorMirrorProcessor::~MirrorMirrorProcessor()
{
    stopTimer();
    alignThread->stopThread (3000);
    loader.removeAllJobs (true, 30000);

    if (auto* slot = sourceSlot.exchange (nullptr))
        PremasterRegistry::get().release (slot);
}

bool MirrorMirrorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void MirrorMirrorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int channels = juce::jmax (1, getTotalNumInputChannels());
    loudness.prepare (sampleRate, channels);
    truePeak.prepare (sampleRate, channels);
    premasterLoudness.prepare (sampleRate, channels);
    yoursFeatures.prepare (sampleRate);
    premasterFeatures.prepare (sampleRate);

    momentary.store ((float) mm::LoudnessMeter::silence);
    shortTerm.store ((float) mm::LoudnessMeter::silence);
    integrated.store ((float) mm::LoudnessMeter::silence);
    truePeakMax.store (0.0f);
    truePeakRecent.store (0.0f);
    premasterIntegrated.store ((float) mm::LoudnessMeter::silence);

    // Hosts may send bigger blocks than announced; the mixer works in chunks of this size.
    chunkSize = juce::jlimit (64, 8192, samplesPerBlock);
    scratchIn.setSize (2, chunkSize);
    scratchSource.setSize (2, chunkSize);
    scratchOut.setSize (2, chunkSize);
    scratchPre.setSize (2, chunkSize);
    faderCurve.assign ((size_t) chunkSize, 0.0f);
    matchCurve.assign ((size_t) chunkSize, 0.0f);
    transportCurve.assign ((size_t) chunkSize, 0.0f);
    alignPre.assign ((size_t) chunkSize, 0.0f);
    alignPost.assign ((size_t) chunkSize, 0.0f);

    fader.prepare (sampleRate, switchFadeMs);
    for (auto& g : matchGains)
    {
        g.prepare (sampleRate, matchGlideMs);
        g.snap (1.0f);
    }

    transportStep = (float) (1.0 / juce::jmax (1.0, sampleRate * transportFadeMs / 1000.0));
    transportGain = 0.0f;
    lastPremasterWritten = 0;
    premasterStaleBlocks = 1000;

    currentSampleRate.store (sampleRate); // the timer reloads references made at another rate
}

//==============================================================================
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
        premasterLoudness.resetIntegrated();
        truePeak.reset();
        truePeakMax.store (0.0f);
    }

    const int channels = juce::jmin (numInputs, buffer.getNumChannels(), 2);
    if (channels <= 0 || numSamples <= 0)
        return;

    // Your track is always measured as it arrives, before anything is switched.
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

    if (role.load() == (int) Role::premasterSource)
    {
        // Audio passes untouched; a copy goes to the main Mirror Mirror.
        if (auto* slot = sourceSlot.load())
            slot->write (data, channels, numSamples, getSampleRate());
        return;
    }

    const bool isOffline = isNonRealtime();
    offline.store (isOffline);

    // Exporting: never change the audio that gets written to the file.
    if (isOffline)
        return;

    processMain (buffer, channels);
}

const ReferenceTrack* MirrorMirrorProcessor::acquire (int slot) noexcept
{
    auto& r = refs[(size_t) slot];
    auto* track = r.track.load();

    // Hazard pointer: announce the track, then check it was not swapped meanwhile.
    for (;;)
    {
        r.hazard.store (track);
        auto* again = r.track.load();
        if (again == track)
            break;
        track = again;
    }

    if (track != nullptr && std::abs (track->sampleRate - getSampleRate()) > 0.5)
        return nullptr; // made for another sample rate; a reload is on its way

    return track != nullptr && track->getLength() > 0 ? track : nullptr;
}

int MirrorMirrorProcessor::resolveTarget() const noexcept
{
    switch ((Source) source.load())
    {
        case Source::reference:
        {
            const int sel = selectedRef.load();
            if (sel >= 0 && sel < maxReferences && acquired[(size_t) sel] != nullptr)
                return fRef0 + sel;
            return fTrack;
        }

        case Source::premaster:
            return linkedSlot.load() != nullptr ? (int) fPremaster : (int) fTrack;

        case Source::track:
        default:
            return fTrack;
    }
}

double MirrorMirrorProcessor::lufsOf (int faderSource) const noexcept
{
    if (faderSource == fTrack)
        return loudness.getIntegratedLufs();

    if (faderSource == fPremaster)
        return premasterLoudness.getIntegratedLufs();

    if (auto* t = acquired[(size_t) (faderSource - fRef0)])
        return t->integratedLufs;

    return mm::LoudnessMeter::silence;
}

void MirrorMirrorProcessor::processMain (juce::AudioBuffer<float>& buffer, int channels)
{
    const int numSamples = buffer.getNumSamples();

    for (int i = 0; i < maxReferences; ++i)
    {
        acquired[(size_t) i] = acquire (i);

        const auto seek = refs[(size_t) i].seekTo.exchange (-1);
        if (seek >= 0)
            refs[(size_t) i].position.store (seek);
    }

    // Is the DAW playing? Without transport information (standalone), always play.
    bool playing = true;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);
            if (auto sig = pos->getTimeSignature())
                hostBeatsPerBar.store (juce::jmax (1, sig->numerator));
        }

    // Measure your track (before anything is switched) for the comparison.
    {
        const float* const* data = buffer.getArrayOfReadPointers();
        const int made = yoursFeatures.process (data, channels, numSamples, featureScratch.data(), (int) featureScratch.size());
        for (int i = 0; i < made; ++i)
            yoursQueue.push (featureScratch[(size_t) i]);
    }

    // Which source to hear.
    const int target = resolveTarget();
    fader.select (target);
    if (target != fTrack)
        lastOther = target;

    // Loudness match: the louder of (your track, the other source) is turned down.
    const double trackLufs = lufsOf (fTrack);
    const bool matching = matchEnabled.load();
    const auto pair = mm::LoudnessMatch::compute (trackLufs, lufsOf (lastOther));

    for (int s = 0; s < numFaderSources; ++s)
    {
        double db = 0.0;
        if (matching)
            db = s == fTrack ? pair.trackDb : mm::LoudnessMatch::compute (trackLufs, lufsOf (s)).otherDb;

        const float gain = dbToGain (db);
        if (fader.isActive (s) || s == target)
            matchGains[(size_t) s].setTarget (gain);
        else
            matchGains[(size_t) s].snap (gain);
    }

    trackMatchDb.store (matching ? (float) pair.trackDb : 0.0f);
    otherMatchDb.store (matching ? (float) pair.otherDb : 0.0f);

    // Pre-master: has the source copy sent fresh audio since last block?
    if (linkChangedForAudio.exchange (false))
    {
        premasterLoudness.resetIntegrated();
        lastPremasterWritten = 0;
    }

    if (auto* link = linkedSlot.load())
    {
        const auto written = link->ring.getWritten();
        premasterStaleBlocks = written != lastPremasterWritten ? 0 : premasterStaleBlocks + 1;
        lastPremasterWritten = written;
    }
    else
    {
        premasterStaleBlocks = 1000;
    }

    for (int offset = 0; offset < numSamples; offset += chunkSize)
        renderChunk (buffer, channels, offset, juce::jmin (chunkSize, numSamples - offset), playing);

    premasterIntegrated.store ((float) premasterLoudness.getIntegratedLufs());

    for (auto& r : refs)
        r.hazard.store (nullptr);
}

void MirrorMirrorProcessor::renderChunk (juce::AudioBuffer<float>& buffer, int channels, int offset, int n, bool playing)
{
    const int numSamples = buffer.getNumSamples();

    // Your track (mono buses are treated as two identical sides).
    for (int ch = 0; ch < 2; ++ch)
        scratchIn.copyFrom (ch, 0, buffer, juce::jmin (ch, channels - 1), offset, n);

    // Pre-master, delayed by the chain's latency so it lines up with the master.
    bool havePremaster = false;
    auto* link = linkedSlot.load();
    if (link != nullptr && premasterStaleBlocks < 3)
    {
        const uint64_t blockStart = lastPremasterWritten >= (uint64_t) numSamples
                                        ? lastPremasterWritten - (uint64_t) numSamples : 0;
        const auto delay = (uint64_t) premasterDelay.load();
        float* pre[] = { scratchPre.getWritePointer (0), scratchPre.getWritePointer (1) };

        if (blockStart >= delay)
            havePremaster = link->ring.read (pre, 2, blockStart - delay + (uint64_t) offset, n);

        if (havePremaster)
        {
            const float* p[] = { pre[0], pre[1] };
            premasterLoudness.process (p, channels, n);

            const int made = premasterFeatures.process (p, channels, n, featureScratch.data(), (int) featureScratch.size());
            for (int i = 0; i < made; ++i)
                premasterQueue.push (featureScratch[(size_t) i]);
        }

        // Feed the aligner: the undelayed pre-master and your master, both summed to mono.
        float* raw[] = { scratchSource.getWritePointer (0), scratchSource.getWritePointer (1) };
        if (link->ring.read (raw, 2, blockStart + (uint64_t) offset, n))
        {
            for (int i = 0; i < n; ++i)
            {
                alignPre[(size_t) i] = 0.5f * (raw[0][i] + raw[1][i]);
                alignPost[(size_t) i] = 0.5f * (scratchIn.getSample (0, i) + scratchIn.getSample (1, i));
            }
            const float* a[] = { alignPre.data(), alignPost.data() };
            alignRing.write (a, 2, n);
        }
    }

    if (! havePremaster)
        scratchPre.clear (0, n);

    // Reference transport: fade in/out when the DAW starts/stops.
    const bool refsMoving = playing || transportGain > 0.0f;
    for (int i = 0; i < n; ++i)
    {
        transportGain = playing ? juce::jmin (1.0f, transportGain + transportStep)
                                : juce::jmax (0.0f, transportGain - transportStep);
        transportCurve[(size_t) i] = transportGain;
    }

    scratchOut.clear (0, n);
    const int target = fader.getTarget();
    const int selected = selectedRef.load();

    for (int s = 0; s < numFaderSources; ++s)
    {
        const bool audible = fader.isActive (s) || s == target;
        const int refIndex = s - fRef0;
        const ReferenceTrack* track = refIndex >= 0 ? acquired[(size_t) refIndex] : nullptr;

        // The selected reference keeps moving with the DAW even while you listen to
        // your track, like a second song playing alongside.
        if (track != nullptr && refsMoving && (audible || refIndex == selected))
        {
            auto& r = refs[(size_t) refIndex];
            const int64_t length = track->getLength();

            // Play inside the loop if there is one, else the whole song (wrapping at the end).
            int64_t loopStart = r.loopStart.load(), loopEnd = r.loopEnd.load();
            const bool looping = loopEnd > loopStart && loopEnd <= length;
            if (! looping) { loopStart = 0; loopEnd = length; }

            int64_t pos = r.position.load();
            if (pos < loopStart || pos >= loopEnd)
                pos = loopStart;

            if (audible)
            {
                const float* src[] = { track->audio.getReadPointer (0), track->audio.getReadPointer (1) };
                float* dst[] = { scratchSource.getWritePointer (0), scratchSource.getWritePointer (1) };
                const auto fade = (int64_t) juce::jmax (1.0, getSampleRate() * loopFadeMs / 1000.0);

                for (int i = 0; i < n; ++i)
                {
                    // Fade out just before the loop end and in just after its start.
                    float g = transportCurve[(size_t) i];
                    if (looping)
                        g *= (float) juce::jmin ((int64_t) fade, loopEnd - pos, pos - loopStart + 1) / (float) fade;

                    dst[0][i] = src[0][pos] * g;
                    dst[1][i] = src[1][pos] * g;

                    if (++pos >= loopEnd)
                        pos = loopStart;
                }
            }
            else
            {
                pos = loopStart + (pos - loopStart + n) % (loopEnd - loopStart);
            }

            r.position.store (pos);
        }

        if (! audible)
        {
            fader.skip (s, n);
            continue;
        }

        const juce::AudioBuffer<float>* src = &scratchSource;
        if (s == fTrack)          src = &scratchIn;
        else if (s == fPremaster) src = &scratchPre;
        else if (track == nullptr || ! refsMoving) { fader.skip (s, n); continue; }

        fader.render (s, faderCurve.data(), n);
        matchGains[(size_t) s].render (matchCurve.data(), n);
        juce::FloatVectorOperations::multiply (faderCurve.data(), matchCurve.data(), n);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                scratchOut.getWritePointer (ch)[i] += src->getSample (ch, i) * faderCurve[(size_t) i];
    }

    if (channels == 1)
    {
        auto* out = buffer.getWritePointer (0, offset);
        for (int i = 0; i < n; ++i)
            out[i] = 0.5f * (scratchOut.getSample (0, i) + scratchOut.getSample (1, i));
    }
    else
    {
        for (int ch = 0; ch < channels; ++ch)
            buffer.copyFrom (ch, offset, scratchOut, ch, 0, n);
    }
}

MirrorMirrorProcessor::Readings MirrorMirrorProcessor::takeReadings()
{
    return { momentary.load(),
             shortTerm.load(),
             integrated.load(),
             (float) mm::TruePeakMeter::linearToDb (truePeakMax.load()),
             (float) mm::TruePeakMeter::linearToDb (truePeakRecent.exchange (0.0f)) };
}

//==============================================================================
// Message thread.

void MirrorMirrorProcessor::timerCallback()
{
    {
        juce::ValueTree state;
        {
            const juce::ScopedLock sl (pendingStateLock);
            std::swap (state, pendingState);
        }
        if (state.isValid())
            applyState (state);
    }

    collectLoadResults();
    freeRetiredTracks();
    updateComparison();
    updatePremasterLink();

    // A reference made at another sample rate is rebuilt for the new one.
    const double rate = currentSampleRate.load();
    if (rate > 0.0)
        for (int i = 0; i < maxReferences; ++i)
        {
            auto& r = refs[(size_t) i];
            if (! r.loading && r.owned != nullptr && std::abs (r.owned->sampleRate - rate) > 0.5)
                startLoad (i, r.file);
        }
}

void MirrorMirrorProcessor::setSlotFile (int slot, const juce::File& file)
{
    const juce::ScopedLock sl (fileLock);
    refs[(size_t) slot].file = file;
}

void MirrorMirrorProcessor::startLoad (int slot, const juce::File& file)
{
    auto& r = refs[(size_t) slot];
    setSlotFile (slot, file);
    r.loading = true;
    r.error.clear();
    const int generation = ++r.generation;

    double rate = currentSampleRate.load();
    if (rate <= 0.0)
        rate = 48000.0; // not prepared yet; reloaded at the right rate once it is

    loader.addJob ([this, slot, generation, file, rate]
    {
        LoadResult result;
        result.slot = slot;
        result.generation = generation;
        result.track = ReferenceTrack::load (file, rate, result.error);

        const juce::ScopedLock sl (resultsLock);
        loadResults.push_back (std::move (result));
    });
}

void MirrorMirrorProcessor::collectLoadResults()
{
    std::vector<LoadResult> results;
    {
        const juce::ScopedLock sl (resultsLock);
        std::swap (results, loadResults);
    }

    for (auto& result : results)
    {
        auto& r = refs[(size_t) result.slot];
        if (result.generation != r.generation)
            continue; // the slot was changed while this file was loading

        r.loading = false;
        r.error = result.error;

        const bool firstLoad = r.owned == nullptr || r.owned->file != r.file;
        publish (result.slot, std::move (result.track));

        if (firstLoad)
            r.position.store (0);

        if (r.owned != nullptr && selectedRef.load() < 0)
            selectedRef.store (result.slot);
    }
}

void MirrorMirrorProcessor::publish (int slot, std::unique_ptr<ReferenceTrack> track)
{
    auto& r = refs[(size_t) slot];
    r.track.store (track.get());

    if (r.owned != nullptr)
        retired.push_back (std::move (r.owned));

    r.owned = std::move (track);
}

void MirrorMirrorProcessor::freeRetiredTracks()
{
    retired.erase (std::remove_if (retired.begin(), retired.end(), [this] (const auto& t)
    {
        for (auto& r : refs)
            if (r.hazard.load() == t.get())
                return false; // the audio thread may still be reading it
        return true;
    }), retired.end());
}

void MirrorMirrorProcessor::updatePremasterLink()
{
    PremasterSlot* found = nullptr;

    if (role.load() == (int) Role::main)
    {
        found = PremasterRegistry::get().findLiveSource (currentSampleRate.load());

        // Stay with the current source while it is alive, so the link does not flip.
        auto* current = linkedSlot.load();
        if (current != nullptr && current->isLive (currentSampleRate.load(), juce::Time::getMillisecondCounter()))
            found = current;
    }

    if (linkedSlot.exchange (found) != found)
    {
        linkChangedForAudio.store (true);
        linkChangedForAlign.store (true);
        premasterDelay.store (0);
        premasterAligned.store (false);
        alignThread->notify();
    }
}

MirrorMirrorProcessor::ReferenceInfo MirrorMirrorProcessor::getReferenceInfo (int slot) const
{
    ReferenceInfo info;
    if (slot < 0 || slot >= maxReferences)
        return info;

    const auto& r = refs[(size_t) slot];
    info.name = r.file.getFileNameWithoutExtension();
    info.error = r.error;

    if (r.loading)
        info.state = ReferenceInfo::State::loading;
    else if (r.owned != nullptr)
        info.state = ReferenceInfo::State::ready;
    else if (r.error.isNotEmpty())
        info.state = ReferenceInfo::State::failed;

    if (auto* t = r.owned.get())
    {
        info.integratedLufs = t->integratedLufs;
        info.truePeakDb = t->truePeakDb;
        info.lengthSeconds = (double) t->getLength() / t->sampleRate;
        info.position = (double) (r.position.load() % juce::jmax ((int64_t) 1, t->getLength())) / (double) t->getLength();
        info.overview = &t->overview;
    }

    return info;
}

int MirrorMirrorProcessor::getNumReferences() const
{
    int n = 0;
    for (auto& r : refs)
        if (r.loading || r.owned != nullptr)
            ++n;
    return n;
}

int MirrorMirrorProcessor::addReferences (const juce::Array<juce::File>& files)
{
    int added = 0;
    int firstNew = -1;

    for (auto& file : files)
    {
        if (! ReferenceTrack::isSupportedFile (file))
            continue;

        for (int i = 0; i < maxReferences; ++i)
        {
            auto& r = refs[(size_t) i];
            if (r.loading || r.owned != nullptr)
                continue;

            startLoad (i, file);
            if (firstNew < 0)
                firstNew = i;
            ++added;
            break;
        }
    }

    if (firstNew >= 0)
        selectedRef.store (firstNew);

    return added;
}

void MirrorMirrorProcessor::removeReference (int slot)
{
    if (slot < 0 || slot >= maxReferences)
        return;

    auto& r = refs[(size_t) slot];
    ++r.generation; // forget a load in progress
    r.loading = false;
    r.error.clear();
    setSlotFile (slot, {});
    publish (slot, nullptr);
    r.loopStart.store (0);
    r.loopEnd.store (0);

    if (selectedRef.load() == slot)
    {
        int next = -1;
        for (int i = 0; i < maxReferences && next < 0; ++i)
            if (refs[(size_t) i].owned != nullptr || refs[(size_t) i].loading)
                next = i;
        selectedRef.store (next);
    }
}

void MirrorMirrorProcessor::seekReference (int slot, double proportion)
{
    if (slot < 0 || slot >= maxReferences)
        return;

    auto& r = refs[(size_t) slot];
    if (auto* t = r.owned.get())
    {
        const auto target = (int64_t) (juce::jlimit (0.0, 0.999, proportion) * (double) t->getLength());

        // Jumping outside the loop means you want to hear elsewhere: the loop goes.
        if (r.loopEnd.load() > r.loopStart.load() && (target < r.loopStart.load() || target >= r.loopEnd.load()))
            clearLoop (slot);

        r.seekTo.store (target);
    }
}

void MirrorMirrorProcessor::selectReference (int slot)
{
    if (slot >= 0 && slot < maxReferences && (refs[(size_t) slot].owned != nullptr || refs[(size_t) slot].loading))
        selectedRef.store (slot);
}

void MirrorMirrorProcessor::setSource (Source s)    { source.store ((int) s); }
void MirrorMirrorProcessor::setMatchEnabled (bool on) { matchEnabled.store (on); }

void MirrorMirrorProcessor::setRole (Role r)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (role.load() == (int) r && (r == Role::main || sourceSlot.load() != nullptr))
        return;

    role.store ((int) r);

    if (r == Role::premasterSource)
    {
        if (sourceSlot.load() == nullptr)
            sourceSlot.store (PremasterRegistry::get().claim());
    }
    else if (auto* slot = sourceSlot.exchange (nullptr))
    {
        PremasterRegistry::get().release (slot);
    }

    updatePremasterLink();
}

MirrorMirrorProcessor::Status MirrorMirrorProcessor::getStatus() const
{
    Status s;
    s.premasterLinked = linkedSlot.load() != nullptr;
    s.premasterAligned = premasterAligned.load();
    s.premasterDelaySamples = premasterDelay.load();
    s.premasterSourceActive = sourceSlot.load() != nullptr;
    s.premasterLufs = premasterIntegrated.load();
    s.trackMatchDb = trackMatchDb.load();
    s.otherMatchDb = otherMatchDb.load();
    s.offline = offline.load();
    s.sampleRate = currentSampleRate.load();
    return s;
}

//==============================================================================
// Saved with the DAW project.

juce::ValueTree MirrorMirrorProcessor::createState() const
{
    juce::ValueTree state ("MirrorMirror");
    state.setProperty ("version", 2, nullptr);
    state.setProperty ("role", role.load(), nullptr);
    state.setProperty ("source", source.load(), nullptr);
    state.setProperty ("selected", selectedRef.load(), nullptr);
    state.setProperty ("match", matchEnabled.load(), nullptr);
    state.setProperty ("compareWith", (int) compareWith, nullptr);

    const juce::ScopedLock sl (fileLock);

    for (int i = 0; i < maxReferences; ++i)
    {
        const auto& file = refs[(size_t) i].file;
        if (file != juce::File())
        {
            juce::ValueTree ref ("Reference");
            ref.setProperty ("slot", i, nullptr);
            ref.setProperty ("path", file.getFullPathName(), nullptr);
            ref.setProperty ("loopStart", (juce::int64) refs[(size_t) i].loopStart.load(), nullptr);
            ref.setProperty ("loopEnd", (juce::int64) refs[(size_t) i].loopEnd.load(), nullptr);
            state.appendChild (ref, nullptr);
        }
    }

    return state;
}

void MirrorMirrorProcessor::applyState (const juce::ValueTree& state)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (! state.hasType ("MirrorMirror"))
        return;

    setRole ((Role) juce::jlimit (0, 1, (int) state.getProperty ("role", 0)));
    setSource ((Source) juce::jlimit (0, 2, (int) state.getProperty ("source", 0)));
    setMatchEnabled ((bool) state.getProperty ("match", true));
    setCompareWith ((CompareWith) juce::jlimit (0, 1, (int) state.getProperty ("compareWith", 0)));

    for (int i = 0; i < maxReferences; ++i)
        removeReference (i);

    for (const auto& ref : state)
    {
        const int slot = ref.getProperty ("slot", -1);
        const juce::File file (ref.getProperty ("path").toString());

        if (slot >= 0 && slot < maxReferences)
        {
            if (ReferenceTrack::isSupportedFile (file))
            {
                startLoad (slot, file);
                refs[(size_t) slot].loopStart.store ((int64_t) (juce::int64) ref.getProperty ("loopStart", 0));
                refs[(size_t) slot].loopEnd.store ((int64_t) (juce::int64) ref.getProperty ("loopEnd", 0));
            }
            else
            {
                setSlotFile (slot, file);
                refs[(size_t) slot].error = "File not found";
            }
        }
    }

    const int selected = state.getProperty ("selected", -1);
    selectedRef.store (selected >= 0 && selected < maxReferences && refs[(size_t) selected].loading ? selected : -1);
}

void MirrorMirrorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree state;
    {
        const juce::ScopedLock sl (pendingStateLock);
        state = pendingState.isValid() ? pendingState : juce::ValueTree();
    }

    if (! state.isValid())
        state = createState();

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void MirrorMirrorProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        applyState (state);
    }
    else
    {
        const juce::ScopedLock sl (pendingStateLock);
        pendingState = state;
    }
}

//==============================================================================
// Loops.

MirrorMirrorProcessor::Loop MirrorMirrorProcessor::getLoop (int slot) const
{
    Loop loop;
    if (slot < 0 || slot >= maxReferences)
        return loop;

    const auto& r = refs[(size_t) slot];
    const auto* t = r.owned.get();
    const auto start = r.loopStart.load(), end = r.loopEnd.load();

    if (t != nullptr && t->getLength() > 0 && end > start)
    {
        loop.active = true;
        loop.start = (double) start / (double) t->getLength();
        loop.end = (double) end / (double) t->getLength();
    }
    return loop;
}

void MirrorMirrorProcessor::setLoop (int slot, double startProportion, double endProportion)
{
    if (slot < 0 || slot >= maxReferences)
        return;

    auto& r = refs[(size_t) slot];
    const auto* t = r.owned.get();
    if (t == nullptr)
        return;

    const double len = (double) t->getLength();
    auto start = (int64_t) (juce::jlimit (0.0, 1.0, juce::jmin (startProportion, endProportion)) * len);
    auto end = (int64_t) (juce::jlimit (0.0, 1.0, juce::jmax (startProportion, endProportion)) * len);

    // Anything shorter than half a second is a click, not a loop.
    if (end - start < (int64_t) (0.5 * t->sampleRate))
        return;

    // End first when moving later, start first when moving earlier, so the audio thread
    // never sees an empty or reversed region.
    r.loopEnd.store (0);
    r.loopStart.store (start);
    r.loopEnd.store (end);
    r.seekTo.store (start);
}

void MirrorMirrorProcessor::clearLoop (int slot)
{
    if (slot < 0 || slot >= maxReferences)
        return;

    refs[(size_t) slot].loopEnd.store (0);
    refs[(size_t) slot].loopStart.store (0);
}

void MirrorMirrorProcessor::setLoopSeconds (int slot, double seconds)
{
    const auto info = getReferenceInfo (slot);
    if (info.lengthSeconds <= 0.0)
        return;

    const double start = juce::jmin (info.position, juce::jmax (0.0, 1.0 - seconds / info.lengthSeconds));
    setLoop (slot, start, start + seconds / info.lengthSeconds);
}

bool MirrorMirrorProcessor::setLoopBars (int slot, int bars)
{
    const double bpm = hostBpm.load();
    if (bpm <= 0.0)
        return false;

    setLoopSeconds (slot, bars * hostBeatsPerBar.load() * 60.0 / bpm);
    return true;
}

//==============================================================================
// Comparison (message thread).

void MirrorMirrorProcessor::setCompareWith (CompareWith c)
{
    if (c != compareWith)
    {
        compareWith = c;
        hints.reset();
        comparison.theirs = {};
        comparison.hints.clear();
    }
}

mm::FeatureStats MirrorMirrorProcessor::referenceStats (int slot) const
{
    if (slot < 0 || slot >= maxReferences)
        return {};

    const auto& r = refs[(size_t) slot];
    const auto* t = r.owned.get();
    if (t == nullptr || t->features.empty())
        return {};

    size_t first = 0, last = t->features.size();
    const auto start = r.loopStart.load(), end = r.loopEnd.load();
    if (end > start)
    {
        first = juce::jmin (last, (size_t) (start / t->featureBlockLength));
        last = juce::jmin (last, (size_t) (end / t->featureBlockLength) + 1);
    }

    return mm::FeatureStats::compute (t->features.data() + first, last - first);
}

void MirrorMirrorProcessor::updateComparison()
{
    if (clearHistoryRequested.exchange (false))
    {
        yoursHistory.clear();
        premasterHistory.clear();
        hints.reset();
        comparison = {};
    }

    auto drain = [] (auto& queue, std::vector<mm::FeatureBlock>& history)
    {
        mm::FeatureBlock b;
        while (queue.pop (b))
            history.push_back (b);
        if (history.size() > maxHistoryBlocks)
            history.erase (history.begin(), history.begin() + (std::ptrdiff_t) (history.size() - maxHistoryBlocks));
    };
    drain (yoursQueue, yoursHistory);
    drain (premasterQueue, premasterHistory);

    // Recompute about 5 times per second (the timer runs at 15 Hz).
    if (++comparisonTick % 3 != 0)
        return;

    auto recent = [] (const std::vector<mm::FeatureBlock>& h)
    {
        const size_t n = juce::jmin (h.size(), (size_t) (liveWindowSeconds * 10.0));
        return mm::FeatureStats::compute (h.data() + (h.size() - n), n);
    };

    // When the DAW stops, keep showing the last real reading instead of blanks.
    if (auto y = recent (yoursHistory); y.valid)
        comparison.yours = y;

    if (compareWith == CompareWith::premaster)
    {
        if (linkedSlot.load() == nullptr)
            comparison.theirs = {};
        else if (auto p = recent (premasterHistory); p.valid)
            comparison.theirs = p;
        comparison.theirsName = "Pre-master";
        hints.setComparisonName ("the pre-master");
    }
    else
    {
        const int sel = selectedRef.load();
        comparison.theirs = referenceStats (sel);
        comparison.theirsName = sel >= 0 ? "Reference " + juce::String (sel + 1) : juce::String ("Reference");
        hints.setComparisonName ("the reference");
    }

    hints.update (mm::HintEngine::Differences::between (comparison.yours, comparison.theirs), 0.2);
    comparison.hints = hints.getHints (3);
}

//==============================================================================
juce::AudioProcessorEditor* MirrorMirrorProcessor::createEditor()
{
    return new MirrorMirrorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MirrorMirrorProcessor();
}
