// =====================================================================================================================
//  Binocular - LoudnessMeter.cpp
//
//  The loudness measurement (see LoudnessMeter.h).
// =====================================================================================================================

#include "LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bn {

// ---------------------------------------------------------------------------------------------------------------------
//  Starting
// ---------------------------------------------------------------------------------------------------------------------

void LoudnessMeter::prepare(double sr, const Settings& s) {
    sampleRate = sr;
    kWeighting.prepare(sr);
    truePeak.prepare(sr);
    dialogDetector.prepare(sr);
    configure(s);
    reset();
    history.setSpan(s.span);
}

// the channel weights of Leq(m) follow the layout and the LFE switch
void LoudnessMeter::configure(const Settings& s) {
    out.channels = s.channels();
    measure = s.measure;
    leqLfe = s.leqLfe;
    leqMeter.prepare(sampleRate, out.channels, leqLfe);
}

// timeline, histograms, history, maxima, and the memory of every filter and detector
void LoudnessMeter::reset() {
    kWeighting.reset();
    truePeak.reset();
    leqMeter.reset();
    dialogDetector.reset();

    running = {};
    currentSlot = previousSlot = kNoSlot;
    measuredSamples = 0;
    lastPower.fill(0);
    lastLeq.fill(0);
    last30Pos = contiguous = 0;

    timeline.clear(out.firstSlot, out.lastSlot);
    momentaryBlocks.clear();
    shortTermBlocks.clear();
    dialogBlocks.clear();
    history.clear();
    dialogSlots = 0;
    leqTotal = dialogLeqTotal = 0;
    valuesDue = false;

    out.firstSlot = 0;
    out.lastSlot = -1;
    out.measuredSlots = 0;
    out.momentary = out.shortTerm = out.momentaryMax = out.shortTermMax = kNoReading;
    out.momentaryLeqm = out.shortTermLeqm = out.momentaryLeqmMax = out.shortTermLeqmMax = kNoReading;
    out.integrated = out.dialog = out.leqm = out.dialogLeqm = kNoReading;
    out.range = -1;
    out.truePeakMax = 0;
    out.dialogShare = 0;
    out.speechNow = false;
}

// ---------------------------------------------------------------------------------------------------------------------
//  Per block and per sample
// ---------------------------------------------------------------------------------------------------------------------

void LoudnessMeter::beginBlock(const Settings& s, const Transport& t, bool restart) {
    // Another layout (the channel weights differ), another way of measuring, or the LFE switched in or out of Leq(m):
    // the old measurement no longer fits, a new one starts.
    if (s.channels() != out.channels || s.measure != measure || s.leqLfe != leqLfe) {
        configure(s);
        restart = true;
    }
    if (restart)
        reset();
    history.setSpan(s.span);
    if (valuesDue)
        updateValues();

    // Always: measure all the time. Playback and Timecode: only while the DAW plays (or records).
    out.measuring = !s.frozen && (measure == 0 || t.playing);

    // just stopped: the slot in progress counts as it is
    if (!out.measuring && running.samples > 0)
        finishSlot();

    blockPosition = t.position;
    blockSample = 0;
}

// by the DAW position (Timecode) or by the measured time
long long LoudnessMeter::slotOfThisSample() const {
    const double seconds = measure == 2 ? blockPosition + blockSample / sampleRate : measuredSamples / sampleRate;
    return (long long)std::floor(seconds * 10 + 0.000001);
}

void LoudnessMeter::process(const double* x, double denormal) {
    // the peak meters always move, also while the DAW stands and nothing is measured
    if (!out.measuring) {
        truePeak.process(x, out.channels, std::numeric_limits<double>::infinity());
        return;
    }

    // Leq(m) joins the slot before the change of slots below, so a slot's first sample counts to the one before it: one
    // of 4800 samples, kept as it always was so that readings stay comparable (2026-12-23)
    running.leq += leqMeter.process(x);

    const long long slot = slotOfThisSample();
    if (slot != currentSlot) {
        if (running.samples > 0)
            finishSlot();
        currentSlot = slot;
    }
    const double peak = truePeak.process(x, out.channels, running.truePeak);
    running.power += kWeighting.process(x, out.channels, denormal);
    running.truePeak = std::max(running.truePeak, peak);
    running.samples++;
    measuredSamples++;
    blockSample++;
    out.truePeakMax = std::max(out.truePeakMax, peak);

    // Dialog detection hears a mono mix. 5.1 and 7.1: mostly the centre; 7.1 uses the same mix as 5.1, since dialog
    // sits in the centre in both and the extra rears carry none.
    dialogDetector.process(out.channels >= 6 ? x[2] + 0.25 * (x[0] + x[1]) : 0.5 * (x[0] + x[1]), denormal);
}

// the meters take the peaks and set them back to 0
void LoudnessMeter::endBlock() {
    for (int c = 0; c < out.channels; c++) {
        const float peak = truePeak.takeBlockPeak(c);
        if (peak > out.peaks[(size_t)c].load(std::memory_order_relaxed))
            out.peaks[(size_t)c].store(peak, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
//  Per slot
// ---------------------------------------------------------------------------------------------------------------------

// Momentary (the last 4 slots = 400 ms), short-term (the last 30 = 3 s), both in LUFS and in Leq(m), the maxima, the
// dialog decision, then into the timeline and the history. A jump in the timeline (Timecode: the playhead moved) starts
// the blocks again, so a block never mixes two places of the programme.
void LoudnessMeter::finishSlot() {
    contiguous = currentSlot == previousSlot + 1 ? contiguous + 1 : 1;
    previousSlot = currentSlot;
    lastPower[(size_t)last30Pos] = running.power / (double)running.samples;
    lastLeq[(size_t)last30Pos] = running.leq / (double)running.samples;
    last30Pos = (last30Pos + 1) % (int)lastPower.size();

    const bool fullMomentary = contiguous >= 4, fullShortTerm = contiguous >= 30;
    const int momentarySlots = std::min(4, contiguous), shortTermSlots = std::min(30, contiguous);
    const double momentary = meanOfLast(lastPower, momentarySlots), shortTerm = meanOfLast(lastPower, shortTermSlots);
    const double momentaryLeqm = meanOfLast(lastLeq, momentarySlots),
                 shortTermLeqm = meanOfLast(lastLeq, shortTermSlots);
    out.momentary = energyToLufs(momentary);
    out.shortTerm = energyToLufs(shortTerm);
    out.momentaryLeqm = LeqM::toDb(momentaryLeqm);
    out.shortTermLeqm = LeqM::toDb(shortTermLeqm);
    if (fullMomentary) {
        out.momentaryMax = std::max(out.momentaryMax, out.momentary);
        out.momentaryLeqmMax = std::max(out.momentaryLeqmMax, out.momentaryLeqm);
    }
    if (fullShortTerm) {
        out.shortTermMax = std::max(out.shortTermMax, out.shortTerm);
        out.shortTermLeqmMax = std::max(out.shortTermLeqmMax, out.shortTermLeqm);
    }
    out.speechNow = dialogDetector.finishSlot(running.samples);

    SlotReading r;
    r.momentary = fullMomentary ? momentary : 0;
    r.shortTerm = fullShortTerm ? shortTerm : 0;
    r.leqm = running.leq / (double)running.samples;
    r.shortTermLeqm = fullShortTerm ? shortTermLeqm : 0;
    r.truePeak = (float)running.truePeak;
    r.used = true;
    r.dialog = out.speechNow;
    store(currentSlot, r);
    history.add({momentary, momentaryLeqm});
    running = {};
    valuesDue = true;
}

// from the newest slot back
double LoudnessMeter::meanOfLast(const Last30& values, int slots) const {
    const int size = (int)values.size();
    double sum = 0;
    for (int i = 1; i <= slots; i++)
        sum += values[(size_t)((last30Pos - i + size) % size)];
    return sum / slots;
}

// A finished slot into the timeline. If this slot was measured before (Timecode: played again), its old values go
// first, so every moment of the programme counts once, with its latest measurement.
void LoudnessMeter::store(long long slot, const SlotReading& now) {
    SlotReading& kept = timeline[slot];
    if (kept.used) {
        momentaryBlocks.remove(kept.momentary);
        shortTermBlocks.remove(kept.shortTerm);
        if (kept.dialog) {
            dialogBlocks.remove(kept.momentary);
            dialogSlots--;
            dialogLeqTotal -= kept.leqm;
        }
        leqTotal -= kept.leqm;
        out.measuredSlots--;
    }

    momentaryBlocks.add(now.momentary);
    shortTermBlocks.add(now.shortTerm);
    if (now.dialog) {
        dialogBlocks.add(now.momentary);
        dialogSlots++;
        dialogLeqTotal += now.leqm;
    }
    leqTotal += now.leqm;
    out.measuredSlots++;
    kept = now;

    // the measured range (a slot played again in Timecode mode stays inside it)
    if (out.lastSlot < out.firstSlot) {
        out.firstSlot = out.lastSlot = slot;
    } else {
        out.firstSlot = std::min(out.firstSlot, slot);
        out.lastSlot = std::max(out.lastSlot, slot);
    }
}

// One slot of the timeline, for the whole-mix graph and the report (2026-12-16). A slot outside the measured range, or
// one the 5-hour ring has written over since, reads as not measured.
SlotReading LoudnessMeter::slotAt(long long slot) const {
    const bool kept = slot >= out.firstSlot && slot <= out.lastSlot && slot > out.lastSlot - Timeline::kSlots;
    return kept ? timeline[slot] : SlotReading{};
}

// ---------------------------------------------------------------------------------------------------------------------
//  The values that need the whole measurement
// ---------------------------------------------------------------------------------------------------------------------
//
//   integrated     mean of the momentary blocks above -70 LUFS and above (their mean - 10 LU)
//   dialog-gated   mean of the momentary blocks found to be dialog (above -70 LUFS)
//   loudness range from the short-term values above -70 LUFS and above (their mean - 20 LU): 95th minus 10th percentile
//                  (EBU Tech 3342)
//   Leq(m)         mean of all slots, without a gate (2026-12-18); for the dialog the mean of the slots with dialog
void LoudnessMeter::updateValues() {
    const auto momentaryAll = momentaryBlocks.above(0);
    out.integrated =
        momentaryAll.empty() ? kNoReading : momentaryBlocks.above(GatingHistogram::gate(momentaryAll, 10)).loudness();

    out.dialog = dialogBlocks.above(0).loudness();
    out.dialogShare = out.measuredSlots > 0 ? (double)dialogSlots / out.measuredSlots : 0;

    const auto shortTermAll = shortTermBlocks.above(0);
    const int gate = shortTermAll.empty() ? 0 : GatingHistogram::gate(shortTermAll, 20);
    const bool ranged = !shortTermAll.empty() && shortTermBlocks.above(gate).blocks > 0.5;
    out.range = ranged ? shortTermBlocks.spread(gate, 0.1, 0.95) : -1;

    out.leqm = out.measuredSlots > 0 ? LeqM::toDb(std::max(0.0, leqTotal) / out.measuredSlots) : kNoReading;
    out.dialogLeqm = dialogSlots > 0 ? LeqM::toDb(std::max(0.0, dialogLeqTotal) / dialogSlots) : kNoReading;
    valuesDue = false;
}

}  // namespace bn
