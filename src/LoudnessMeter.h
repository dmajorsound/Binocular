// =====================================================================================================================
//  Binocular - LoudnessMeter.h
//
//  Loudness after ITU-R BS.1770-4, EBU R128 and EBU Tech 3342: momentary, short-term, integrated, loudness range, true
//  peak, the dialog-gated loudness, Leq(m), and the history for the graph and the report. It fills LoudnessReadings.
//
//  The timeline is cut into 100 ms slots. Every slot keeps its momentary block (the last 400 ms) and its short-term
//  value (the last 3 s), so a slot measured again (Timecode mode: the same part played again) replaces the old one
//  instead of counting twice.
//
//  The parts, each in a file of its own: KWeighting (the loudness filter), TruePeak, LeqM, DialogDetector, Timeline
//  (all slots), GatingHistogram (the gates), HistoryGraph.
//
//  All of it runs on the audio thread and always, also with the window closed, so a measurement is never interrupted.
// =====================================================================================================================

#pragma once

#include <array>
#include "DialogDetector.h"
#include "GatingHistogram.h"
#include "HistoryGraph.h"
#include "KWeighting.h"
#include "LeqM.h"
#include "Readings.h"
#include "Settings.h"
#include "Timeline.h"
#include "TruePeak.h"

namespace bn {

class LoudnessMeter {
public:
    explicit LoudnessMeter(LoudnessReadings& readings) : out(readings), history(readings) {}

    // a new sample rate or a restart of playback: the filters, and a new, empty measurement
    void prepare(double sampleRate, const Settings& s);

    // Before the samples of a block: settings that changed, the values that are due, and whether this block is measured
    // at all. restart: the Reset button, or "New measurement" on DAW play.
    void beginBlock(const Settings& s, const Transport& t, bool restart);

    // one sample of every channel. denormal: a tiny offset (see Analyzer::process)
    void process(const double* x, double denormal);

    // after the block: the true peaks for the meters
    void endBlock();

    // one slot of the measurement (slot: as Settings::measure counts them)
    SlotReading slotAt(long long slot) const;

private:
    // the 100 ms being measured
    struct RunningSlot {
        double power = 0;     // K-weighted, summed
        double leq = 0;       // M-weighted, summed
        double truePeak = 0;  // linear
        long long samples = 0;
    };

    // a slot far from any real one: nothing measured yet
    static constexpr long long kNoSlot = -1000000000;

    void configure(const Settings& s);  // channels, way of measuring and Leq(m) as set
    void reset();                       // a new, empty measurement
    long long slotOfThisSample() const;
    void finishSlot();  // the running slot is over: into the readings and the timeline

    // the last 3 s of one weighting, slot by slot
    using Last30 = std::array<double, 30>;
    double meanOfLast(const Last30& values, int slots) const;
    void store(long long slot, const SlotReading& reading);
    void updateValues();  // integrated, dialog, range, Leq(m)

    LoudnessReadings& out;
    double sampleRate = 48000;

    // ---- the settings of this measurement
    int measure = -1;
    bool leqLfe = true;

    // ---- the filters and meters every sample goes through
    KWeighting kWeighting;
    TruePeak truePeak;
    LeqM leqMeter;
    DialogDetector dialogDetector;

    // ---- the slot being filled
    RunningSlot running;
    long long currentSlot = kNoSlot, previousSlot = kNoSlot, measuredSamples = 0;
    double blockPosition = 0;  // the DAW position at the start of this block, seconds
    int blockSample = 0;       // samples of this block so far

    // ---- the last 3 s, slot by slot
    Last30 lastPower{}, lastLeq{};  // K-weighted (LUFS), M-weighted (Leq(m))
    int last30Pos = 0;
    int contiguous = 0;  // slots in a row without a jump

    // ---- the whole measurement
    Timeline timeline;
    GatingHistogram momentaryBlocks, shortTermBlocks, dialogBlocks;
    HistoryGraph history;
    int dialogSlots = 0;
    double leqTotal = 0, dialogLeqTotal = 0;  // the sum of the slots' M-weighted powers: all, and those with dialog
    bool valuesDue = false;
};

}  // namespace bn
