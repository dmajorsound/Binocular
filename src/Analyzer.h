// =====================================================================================================================
//  Binocular - Analyzer.h
//
//  The measuring part of Binocular. It knows nothing about JUCE or the window; it takes audio and produces readings.
//  This class is the way in: it passes every block on to the parts that measure, and offers all their readings
//  (Readings.h) in one place:
//
//    BandAnalyzer   correlation and mono loss in 4 to 256 frequency bands, plus the time offset and polarity between
//                   the two sides
//    TotalMeter     the full-signal correlation, balance and width
//    Scopes         the goniometer trace, and for 5.1 and 7.1 the energy vector of the speakers (the vectorscope)
//    LoudnessMeter  loudness after ITU-R BS.1770 / EBU R128: momentary, short-term, integrated, loudness range, true
//                   peak, a dialog-gated value (with Binocular's own dialog detection), Leq(m) and a history
//
//  Threads:
//    - process() runs on the audio thread. It does the work that has to see every sample: loudness, true peak,
//      dialog detection, the goniometer, and copying the input into a history buffer for the FFTs.
//    - work() does the FFT work (bands, offset, polarity). The plug-in calls it from a worker thread (async = true);
//      the tests leave async off, and process() then calls it at the end of every block.
//    - With no window open (displays == 0) the bands, the goniometer and the vectorscope rest; loudness and true peak
//      always run, so a measurement is never interrupted by closing the window.
//    - The editor reads the results without a lock. A reading may be one block old, which a meter never shows.
//      Requests from the editor (clear the lows, reset the loudness) go through atomics.
//
//  2026-12-23 (Bernd's wish for clean, object-oriented code): before, all of this was one class with one process()
//  function. Each part now has its own class and file; the measuring itself is unchanged to the last bit.
// =====================================================================================================================

#pragma once

#include <algorithm>
#include <atomic>
#include "BandAnalyzer.h"
#include "LoudnessMeter.h"
#include "Readings.h"
#include "Scopes.h"
#include "Settings.h"
#include "TotalMeter.h"

namespace bn {

// One per plug-in instance.
class Analyzer : public BandReadings, public TotalReadings, public ScopeReadings, public LoudnessReadings {
public:
    static constexpr int kMaxCh = LoudnessReadings::kMaxCh;
    static constexpr const auto& kBandCounts = BandAnalyzer::kBandCounts;
    static constexpr int kSlots = Timeline::kSlots;
    static_assert(kMaxCh == ScopeReadings::kMaxCh && kMaxCh == TruePeak::kMaxCh && kMaxCh == KWeighting::kMaxCh &&
                      kMaxCh == LeqM::kMaxChannels,
                  "every part measures the same channels");

    // a fresh start at this sample rate: every reading, the loudness measurement, the history
    void prepare(double sampleRate, const Settings& s);

    // ch: the input, 2 channels (L, R), 6 (L, R, C, LFE, Ls, Rs) or 8 (L, R, C, LFE, Lss, Rss, Lrs, Rrs)
    template <class Real>
    void process(const Real* const* ch, int n, const Settings& s, const Transport& t);

    // the FFT work that is due (bands, offset, polarity, the held lows). Thread-safe against process().
    void work() { bandAnalyzer.work(); }

    bool async = false;            // true: a worker thread calls work(); false: process() does
    std::atomic<int> displays{1};  // open editors; 0: bands, goniometer and vectorscope rest

    // ---- requests from the editor
    std::atomic<bool> clearLows{false};      // the held lows start again
    std::atomic<bool> resetLoudness{false};  // a new loudness measurement

    bool brokenSamples = false;  // samples that are not numbers came in (audio thread only)

    double sampleRate = 48000;

    // ---- the whole loudness measurement, slot by slot (slot: as Settings::measure counts them)
    bool hasSlots() const { return lastSlot >= firstSlot; }

    // the first slot that is still kept (the timeline holds five hours)
    long long firstKeptSlot() const { return std::max(firstSlot, lastSlot - kSlots + 1); }

    SlotReading slotAt(long long slot) const { return loudness.slotAt(slot); }

private:
    BandAnalyzer bandAnalyzer{*this, *this};
    TotalMeter totalMeter{*this};
    Goniometer goniometer{*this};
    Vectorscope vectorscope{*this};
    LoudnessMeter loudness{*this};
    double denormal = 1e-18;  // alternating -360 dB offset keeps the meter averages out of denormals
};

}  // namespace bn
