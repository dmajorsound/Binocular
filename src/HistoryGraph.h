// =====================================================================================================================
//  Binocular - HistoryGraph.h
//
//  The loudness history graph: the chosen span (1 minute to 5 hours) divided into 360 steps, each the mean momentary
//  energy of its slots, K-weighted for LUFS and M-weighted for Leq(m). It fills LoudnessReadings::stepEnergy, stepLeqm,
//  stepCount, newestStep and historyCount.
//
//  Why both at once (2026-12-25, Bernd's wish for Leq(m) with the cinema targets): the measuring does not know the
//  target, and this way another target shows its own history at once, also for what was already measured.
//
//  Every slot is kept too (up to 5 hours), so another span can be drawn at once from what was already measured.
// =====================================================================================================================

#pragma once

#include <vector>
#include "Readings.h"

namespace bn {

class HistoryGraph {
public:
    explicit HistoryGraph(LoudnessReadings& readings);

    // how many 100 ms slots one span covers (span: 0..6 = 1, 5, 15, 30 min, 1, 2, 5 h)
    static int spanSlots(int span);

    // the 400 ms ending in one slot: K-weighted energy and M-weighted power
    struct Momentary {
        double energy = 0, leqm = 0;
    };

    void clear();                  // a new measurement
    void setSpan(int span);        // another span: the 360 steps are built again from the kept slots
    void add(const Momentary& m);  // one more slot

private:
    int stepOf(long long slot) const;  // the step a slot belongs to
    void clearSteps();
    void addToStep(long long slot, const Momentary& m);

    LoudnessReadings& out;
    std::vector<Momentary> ring;  // every measured slot, in order
    int span = -1;                // the span the steps are built for
    int slotsShown = 0;           // its length in slots
};

}  // namespace bn
