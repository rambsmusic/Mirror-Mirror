#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PremasterLink.h"
#include "ReferenceTrack.h"
#include "mm/AudioRing.h"
#include "mm/DelayEstimator.h"
#include "mm/Features.h"
#include "mm/Findings.h"
#include "mm/Hints.h"
#include "mm/Listen.h"
#include "mm/SpscQueue.h"
#include "mm/LoudnessMeter.h"
#include "mm/SourceFader.h"
#include "mm/TruePeakMeter.h"

/**
    Reference tracks, instant A/B switching, loudness matching, measurements and the TEST.

    Main copy (last on the master bus): you hear your track, one of up to 3 reference
    tracks, or the pre-master, switching without clicks. Whichever is louder is turned
    down so the comparison is fair. During an offline export the audio passes untouched.

    Pre-master source copy (first on the master bus): passes audio untouched and hands
    a copy of it to the main copy (see PremasterLink).

    Threads: the audio thread never allocates or locks. Reference tracks are swapped in
    with hazard pointers; readings go to the UI through atomics.
*/
class MirrorMirrorProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    MirrorMirrorProcessor();
    ~MirrorMirrorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    static constexpr int maxReferences = 3;

    enum class Source { track = 0, reference = 1, premaster = 2 };
    enum class Role { main = 0, premasterSource = 1 };

    /** Readings of your track for the meters. LUFS values are mm::LoudnessMeter::silence when there is nothing yet. */
    struct Readings
    {
        float momentaryLufs, shortTermLufs, integratedLufs;
        float truePeakMaxDb;    // highest true peak since the last reset
    };

    Readings getMeters() const;

    /** Asks the audio thread to restart integrated loudness and the true-peak hold. */
    void requestReset() { resetRequested.store (true); clearHistoryRequested.store (true); }

    //==============================================================================
    // Everything below: message thread only.

    struct ReferenceInfo
    {
        enum class State { empty, loading, ready, failed };
        State state = State::empty;
        juce::String name, error;
        double integratedLufs = -1.0e9;
        float truePeakDb = -100.0f;
        double lengthSeconds = 0.0;
        double position = 0.0;                  // play position, 0..1
        const std::vector<float>* overview = nullptr;
    };

    ReferenceInfo getReferenceInfo (int slot) const;
    int getNumReferences() const;

    /** Puts files into free slots. Returns how many were accepted (the rest did not fit). */
    int addReferences (const juce::Array<juce::File>&);
    void removeReference (int slot);
    void seekReference (int slot, double proportion);

    void selectReference (int slot);
    int getSelectedReference() const { return selectedRef.load(); }

    void setSource (Source);
    Source getSource() const { return (Source) source.load(); }

    void setMatchEnabled (bool);
    bool isMatchEnabled() const { return matchEnabled.load(); }

    void setRole (Role);
    Role getRole() const { return (Role) role.load(); }

    //==============================================================================
    // Loops on references. A loop is a region of the reference that repeats.

    struct Loop
    {
        bool active = false;
        double start = 0.0, end = 1.0;  // proportions of the track, 0..1
    };

    Loop getLoop (int slot) const;
    void setLoop (int slot, double startProportion, double endProportion);
    void clearLoop (int slot);
    /** Loop of `seconds` starting at the play position. */
    void setLoopSeconds (int slot, double seconds);
    /** Loop of `bars` bars (using the DAW tempo) starting at the play position. */
    bool setLoopBars (int slot, int bars);
    /** Tempo from the DAW, or 0 if unknown. */
    double getHostBpm() const { return hostBpm.load(); }
    int getHostBeatsPerBar() const { return hostBeatsPerBar.load(); }

    //==============================================================================
    // Listening tools. They change only what you hear, never the measurements or an export.

    void setListenMode (mm::ListenMode m) { listenMode.store ((int) m); }
    mm::ListenMode getListenMode() const { return (mm::ListenMode) listenMode.load(); }
    /** An mm::Band, or mm::ListenProcessor::allBands. */
    void setListenBand (int band) { listenBand.store (band); }
    int getListenBand() const { return listenBand.load(); }

    //==============================================================================
    // Measurements for the dashboard windows. Updated about 5 times per second.

    /** Whose audio a window shows. Numbered like Source. */
    enum class Subject { track = 0, reference = 1, premaster = 2 };

    /** Your track and the pre-master: the last few seconds. The reference: its loop, or the whole song. */
    const mm::FeatureStats& getStats (Subject s) const { return live[(size_t) s]; }

    /** Like getStats, but over the last 3 seconds, so phase problems show up quickly. */
    const mm::FeatureStats& getRecentStats (Subject s) const { return recentLive[(size_t) s]; }

    /** Live hints against the reference or the pre-master. */
    const std::vector<mm::HintEngine::Hint>& getHints (Subject against) const { return against == Subject::premaster ? premasterHints : referenceHints; }

    /** Seconds of your track used for the live comparison. */
    static constexpr double liveWindowSeconds = 8.0;

    /**
        Copies the newest audio of a subject for the panorama. `stamp` identifies the moment:
        returns false when nothing new has played since the stamp that was passed in.
    */
    bool readScope (Subject, float* left, float* right, int numSamples, int64_t& stamp) const;

    //==============================================================================
    // TEST / ROAST ME: listens to a stretch of your track, then ranks the differences.

    enum class TestState { idle, listening, done };
    struct TestStatus
    {
        TestState state = TestState::idle;
        double seconds = 0.0, targetSeconds = 30.0;
        bool hearing = false;       // sound arrived recently (false: the DAW is stopped)
        int id = 0;                 // changes with every finished test
    };

    TestStatus getTestStatus() const;
    /** Listens for 30 s, or for one pass of the reference's loop if that is shorter. */
    void startTest();
    /** Stops early: uses what was heard if it is at least 4 s, else cancels. */
    void stopTest();
    void clearTest();
    std::vector<mm::Finding> getFindings (Subject against, bool roast) const;
    /** False if the test had nothing to compare with (no reference, or no pre-master). */
    bool testHas (Subject s) const { return testStats[(size_t) s].valid; }

    void setRoastMode (bool on) { roastMode.store (on); }
    bool isRoastMode() const { return roastMode.load(); }

    //==============================================================================
    /** The dashboard's windows and views, saved with the DAW project (XML text). */
    void setLayoutXml (const juce::String&);
    juce::String getLayoutXml() const;
    /** Changes when a saved project replaces the layout. */
    int getLayoutGeneration() const { return layoutGeneration.load(); }

    struct Status
    {
        bool premasterLinked = false;     // main copy: a pre-master source is sending audio
        bool premasterAligned = false;    // chain delay measured
        int premasterDelaySamples = 0;
        bool premasterSourceActive = false; // pre-master copy: it has a slot to send into
        float premasterLufs = -1.0e9f;    // integrated, aligned pre-master
        float trackMatchDb = 0.0f;        // gain applied to your track for matching
        float otherMatchDb = 0.0f;        // gain applied to the reference / pre-master
        bool offline = false;             // DAW is exporting: audio passes untouched
        double sampleRate = 0.0;
    };

    Status getStatus() const;

private:
    //==============================================================================
    enum FaderSource { fTrack = 0, fPremaster = 1, fRef0 = 2, numFaderSources = fRef0 + maxReferences };

    struct RefSlot
    {
        std::atomic<ReferenceTrack*> track { nullptr };   // published track (owned by ownedTracks)
        std::atomic<ReferenceTrack*> hazard { nullptr };  // the track the audio thread is reading
        std::atomic<int64_t> position { 0 };
        std::atomic<int64_t> seekTo { -1 };
        std::atomic<int64_t> loopStart { 0 }, loopEnd { 0 };  // samples; end <= start means no loop

        // Message thread only (file is also read under fileLock when saving).
        juce::File file;
        std::unique_ptr<ReferenceTrack> owned;
        bool loading = false;
        int generation = 0;
        juce::String error;
    };

    struct LoadResult
    {
        int slot = 0, generation = 0;
        std::unique_ptr<ReferenceTrack> track;
        juce::String error;
    };

    class AlignThread;

    void timerCallback() override;
    void startLoad (int slot, const juce::File&);
    void setSlotFile (int slot, const juce::File&);
    void collectLoadResults();
    void publish (int slot, std::unique_ptr<ReferenceTrack>);
    void freeRetiredTracks();
    void updatePremasterLink();
    void applyState (const juce::ValueTree&);
    void updateMeasurements();
    void finishTest();
    mm::FeatureStats referenceStats (int slot) const;
    juce::ValueTree createState() const;

    // Audio thread helpers.
    void processMain (juce::AudioBuffer<float>&, int numChannels);
    void renderChunk (juce::AudioBuffer<float>&, int numChannels, int offset, int numSamples, bool playing);
    const ReferenceTrack* acquire (int slot) noexcept;
    int resolveTarget() const noexcept;
    double lufsOf (int faderSource) const noexcept;

    //==============================================================================
    // Meters for your track.
    mm::LoudnessMeter loudness;
    mm::TruePeakMeter truePeak;

    std::atomic<float> momentary { (float) mm::LoudnessMeter::silence };
    std::atomic<float> shortTerm { (float) mm::LoudnessMeter::silence };
    std::atomic<float> integrated { (float) mm::LoudnessMeter::silence };
    std::atomic<float> truePeakMax { 0.0f };
    std::atomic<bool> resetRequested { false };

    // Controls (written by the UI, read by the audio thread).
    std::atomic<int> source { (int) Source::track };
    std::atomic<int> selectedRef { -1 };
    std::atomic<bool> matchEnabled { true };
    std::atomic<int> role { (int) Role::main };

    // References.
    std::array<RefSlot, maxReferences> refs;
    std::vector<std::unique_ptr<ReferenceTrack>> retired; // replaced tracks waiting to be freed
    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Mirror Mirror loader").withNumberOfThreads (1) };
    juce::CriticalSection resultsLock;
    std::vector<LoadResult> loadResults;
    std::array<const ReferenceTrack*, maxReferences> acquired {}; // audio thread: this block's tracks

    // Pre-master link.
    std::atomic<PremasterSlot*> sourceSlot { nullptr };  // pre-master copy: where it sends
    std::atomic<PremasterSlot*> linkedSlot { nullptr };  // main copy: where it listens
    std::atomic<int> premasterDelay { 0 };
    std::atomic<bool> premasterAligned { false };
    std::atomic<bool> linkChangedForAudio { false };     // audio thread: restart pre-master loudness
    std::atomic<bool> linkChangedForAlign { false };     // AlignThread: forget the old delay
    mm::AudioRing alignRing;                              // audio thread -> AlignThread (pre, master) mono
    std::unique_ptr<AlignThread> alignThread;
    mm::LoudnessMeter premasterLoudness;
    std::atomic<float> premasterIntegrated { (float) mm::LoudnessMeter::silence };
    uint64_t lastPremasterWritten = 0;
    int premasterStaleBlocks = 1000;

    // Mixing.
    mm::SourceFader<numFaderSources> fader;
    std::array<mm::SmoothedGain, numFaderSources> matchGains;
    int lastOther = fRef0;
    float transportGain = 0.0f, transportStep = 0.001f;
    juce::AudioBuffer<float> scratchIn, scratchSource, scratchOut, scratchPre;
    std::vector<float> faderCurve, matchCurve, transportCurve, alignPre, alignPost;
    int chunkSize = 512;
    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<float> trackMatchDb { 0.0f }, otherMatchDb { 0.0f };
    std::atomic<bool> offline { false };

    // Listening tools (output only).
    mm::ListenProcessor listen;
    std::atomic<int> listenMode { (int) mm::ListenMode::stereo };
    std::atomic<int> listenBand { mm::ListenProcessor::allBands };

    // Audio thread -> UI, for the panorama. Sized once, in the constructor.
    mm::AudioRing trackScope, premasterScope;

    // Reference file paths can be read from the DAW's saving thread.
    juce::CriticalSection fileLock;

    // Live measurements: audio thread -> message thread.
    mm::FeatureExtractor yoursFeatures, premasterFeatures;
    mm::SpscQueue<mm::FeatureBlock, 512> yoursQueue, premasterQueue;
    std::array<mm::FeatureBlock, 16> featureScratch {};
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<int> hostBeatsPerBar { 4 };
    std::atomic<bool> clearHistoryRequested { false };

    // Message thread: recent history and the measurements shown in the UI.
    std::vector<mm::FeatureBlock> yoursHistory, premasterHistory;
    std::array<mm::FeatureStats, 3> live, recentLive;
    mm::HintEngine referenceHintEngine, premasterHintEngine;
    std::vector<mm::HintEngine::Hint> referenceHints, premasterHints;
    int measureTick = 0;

    // Message thread: the TEST.
    TestState testState = TestState::idle;
    std::vector<mm::FeatureBlock> testTrack, testPremaster;
    size_t testTargetBlocks = 300;
    int testSilentTicks = 0, testId = 0;
    std::array<mm::FeatureStats, 3> testStats;
    std::atomic<bool> roastMode { false };

    // Guarded by fileLock.
    juce::String layoutXml;
    std::atomic<int> layoutGeneration { 0 };

    // State that arrived off the message thread, applied by the timer.
    juce::CriticalSection pendingStateLock;
    juce::ValueTree pendingState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorMirrorProcessor)
};
